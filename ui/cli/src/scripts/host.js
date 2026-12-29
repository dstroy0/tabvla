// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// host.js: the host of one script plugin. The window starts it with Node's permission model, and the host reads no
// file but itself. The plugin's code runs in a context of its own. That context holds `tabvla`, `console` and the
// timers, and no `require`, `process` or `fetch`. The name `orior` in it is the same object. The context and the host refuse code made from a string.
//
// The host and the window speak over the standard input and output, each message framed as the Language Server
// Protocol frames it. The window sends `initialize` with the plugin's id, its code and its stored state. Then it sends
// `tabvla/ask` for each ask, and `tabvla/saveState` for the state to store before `shutdown`. The host sends `tabvla/call` for
// each `tabvla.*` call that the plugin makes. A call that the window refuses answers `{tabvlaError}`. The window sends
// `tabvla/process` for each piece of a program's output and for its end (scripts.c, scripts_calls.c,
// scripts_processes.c)
"use strict";
const vm = require("node:vm");
const { EventEmitter } = require("node:events");
const { PassThrough } = require("node:stream");

// the requests that wait on an answer from the window, by id, and the next id
const waiting = new Map();
let next = 1;
// the handlers that the plugin registers: commands by id, events by name, its server's messages by method
const handlers = { command: new Map(), event: new Map(), server: new Map() };
// the function that gives the state to keep, and the state that the last stop stored
let stateSaver = null;
let stored = null;

// one message written to the window, framed
function written(message) {
  const body = Buffer.from(JSON.stringify(message), "utf8");
  process.stdout.write(`Content-Length: ${body.length}\r\n\r\n`);
  process.stdout.write(body);
}

// one `tabvla.*` call sent to the window: a promise of its result
function called(name, args) {
  const id = next;
  next += 1;
  return new Promise((resolve, reject) => {
    waiting.set(id, {
      resolve: (result) =>
        result !== null && typeof result === "object" && "tabvlaError" in result
          ? reject(new Error(String(result.tabvlaError)))
          : resolve(result),
      reject,
    });
    written({ jsonrpc: "2.0", id, method: "tabvla/call", params: { name, args } });
  });
}

// The programs that the plugin asked for, by the host's key of each, and the next key. Each holds its stand-in and the
// call that ends the stand-in
const processes = new Map();
let nextProcess = 1;

// A program that the plugin asks tabvla to start, as `spawn` of node:child_process gives one. The stand-in comes back
// at once, with its three streams, and so the plugin's listeners go on it before tabvla answers. What the plugin writes
// to its input waits in the stream until tabvla lets the program start. Then tabvla sends each byte to the program and
// each byte of its output back. A refused start gives the stand-in `error`, then `exit` and `close`
function spawned(command, words, options) {
  const key = nextProcess;
  nextProcess += 1;
  const dummy = new EventEmitter();
  dummy.stdin = new PassThrough();
  dummy.stdout = new PassThrough();
  dummy.stderr = new PassThrough();
  dummy.exitCode = null;
  dummy.killed = false;
  let started = false;
  let ended = false;
  const ending = (code, error) => {
    if (ended) {
      return;
    }
    ended = true;
    processes.delete(key);
    if (error !== null) {
      dummy.emit("error", error);
    }
    dummy.stdout.end();
    dummy.stderr.end();
    dummy.exitCode = code;
    dummy.emit("exit", code, null);
    dummy.emit("close", code, null);
  };
  dummy.kill = () => {
    dummy.killed = true;
    if (started) {
      called("process.kill", [key]).catch(() => {});
    }
    return true;
  };
  processes.set(key, { dummy, ending });
  const listed = Array.isArray(words) ? words.map(String) : [];
  called("process.start", [String(command), listed, options?.cwd ?? null, key]).then(
    () => {
      started = true;
      if (dummy.killed) {
        called("process.kill", [key]).catch(() => {});
      }
      dummy.stdin.on("data", (piece) =>
        called("process.write", [key, Buffer.from(piece).toString("base64")]).catch(() => {}),
      );
      dummy.stdin.on("end", () => called("process.close", [key]).catch(() => {}));
      dummy.emit("spawn");
    },
    (error) => ending(null, error),
  );
  return dummy;
}

// one notification `tabvla/process` of the window: a piece of a program's output or errors, or its end
function processed(params) {
  const one = processes.get(Number(params?.key));
  if (one === undefined) {
    return;
  }
  if (params.stream === "stdout" || params.stream === "stderr") {
    one.dummy[params.stream].write(Buffer.from(String(params.data ?? ""), "base64"));
    return;
  }
  if ("exit" in params) {
    one.ending(params.exit === null ? null : Number(params.exit), null);
  }
}

// a handler registered under `name` for the asks of the `source` given. A command or a server method has one
// handler, and an event has a list of them
function registered(source, name, fn) {
  if (typeof fn !== "function") {
    return;
  }
  if (source === "event") {
    const list = handlers.event.get(name) ?? [];
    list.push(fn);
    handlers.event.set(name, list);
    return;
  }
  // a server method that a plugin names under `orior/` goes in under `tabvla/`
  handlers[source].set(String(name).replace(/^orior\//, "tabvla/"), fn);
}

// The families of calls that the window answers. Each call goes to the window under its dotted name
const FAMILIES = {
  server: ["start", "stop", "request", "notify"],
  panels: ["show", "hide"],
  tree: ["files", "relative"],
  files: ["read", "write"],
  secrets: ["read", "write"],
  settings: ["read", "write"],
  marks: ["set"],
  chrome: ["set"],
  editor: ["text", "active"],
  theme: ["colors"],
  git: ["ignored"],
  net: ["request"],
};

// the `tabvla` that the plugin sees
function tabvlaMade() {
  const tabvla = {};
  for (const [family, names] of Object.entries(FAMILIES)) {
    tabvla[family] = {};
    for (const name of names) {
      tabvla[family][name] = (...args) => called(`${family}.${name}`, args);
    }
  }
  tabvla.open = (...args) => called("open", args);
  tabvla.browse = (...args) => called("browse", args);
  tabvla.on = (name, fn) => registered("event", name, fn);
  tabvla.commands = { on: (id, fn) => registered("command", id, fn) };
  tabvla.server.on = (method, fn) => registered("server", method, fn);
  tabvla.process = Object.freeze({ spawn: spawned });
  tabvla.saveState = (fn) => {
    stateSaver = typeof fn === "function" ? fn : null;
  };
  Object.defineProperty(tabvla, "state", { get: () => stored, enumerable: true });
  return Object.freeze(tabvla);
}

// a line that the plugin logs, sent to the window as the protocol's log message
function logged(type, args) {
  const text = args.map((one) => (typeof one === "string" ? one : JSON.stringify(one))).join(" ");
  written({ jsonrpc: "2.0", method: "window/logMessage", params: { type, message: text } });
}

// The plugin's code run as one script in the plugin's context
function loaded(id, code) {
  const made = tabvlaMade();
  const context = vm.createContext(
    {
      tabvla: made,
      orior: made,
      console: {
        log: (...a) => logged(4, a),
        info: (...a) => logged(3, a),
        warn: (...a) => logged(2, a),
        error: (...a) => logged(1, a),
      },
      setTimeout,
      clearTimeout,
      setInterval,
      clearInterval,
      queueMicrotask,
      structuredClone,
      URL,
      TextEncoder,
      TextDecoder,
    },
    { codeGeneration: { strings: false, wasm: false } },
  );
  new vm.Script(code, { filename: `plugin:${id}` }).runInContext(context);
}

// The answer to an ask: the handler of a command or a server method, or each handler of an event in turn. A command
// that a panel's press sends also gets the panel's fields, an object of each field's text by its name
async function asked(params) {
  const source = params?.source;
  const name = String(params?.name ?? "");
  if (source === "event") {
    let result = null;
    // the handlers run in turn, each after the last one ends, and the last one's answer is the event's
    for (const fn of handlers.event.get(name) ?? []) {
      result = await fn(params.value); // NOSONAR
    }
    return result ?? null;
  }
  const fn = handlers[source]?.get(name);
  if (fn === undefined) {
    throw new Error(`the plugin has no ${source} ${name}`);
  }
  return (await fn(params.value, params.fields ?? {})) ?? null;
}

// the answer to a request of the window's, by its method
async function answered(method, params) {
  if (method === "initialize") {
    const options = params?.initializationOptions ?? {};
    stored = options.state ?? null;
    loaded(String(options.id ?? "plugin"), String(options.code ?? ""));
    return {
      capabilities: {
        tabvla: {
          commands: [...handlers.command.keys()],
          events: [...handlers.event.keys()],
          server: [...handlers.server.keys()],
        },
      },
    };
  }
  if (method === "tabvla/ask") {
    return asked(params);
  }
  if (method === "tabvla/saveState") {
    return stateSaver === null ? null : ((await stateSaver()) ?? null);
  }
  if (method === "shutdown") {
    return null;
  }
  throw new Error(`the host has no method ${method}`);
}

// one message from the window: an answer to a call of the plugin's, a request, or a notification
async function received(message) {
  if (message.method === undefined) {
    const one = waiting.get(message.id);
    waiting.delete(message.id);
    if (one !== undefined) {
      if (message.error !== undefined) {
        one.reject(new Error(String(message.error.message ?? "the call failed")));
      } else {
        one.resolve(message.result ?? null);
      }
    }
    return;
  }
  if (message.method === "exit") {
    process.exit(0);
  }
  if (message.method === "tabvla/process") {
    processed(message.params);
    return;
  }
  if (message.id === undefined) {
    return;
  }
  try {
    written({ jsonrpc: "2.0", id: message.id, result: await answered(message.method, message.params) });
  } catch (error) {
    written({ jsonrpc: "2.0", id: message.id, error: { code: -32603, message: String(error?.message ?? error) } });
  }
}

// The frames read from the standard input as they come: the header, then the body of its length
let pending = Buffer.alloc(0);
process.stdin.on("data", (piece) => {
  pending = Buffer.concat([pending, piece]);
  for (;;) {
    const end = pending.indexOf("\r\n\r\n");
    if (end < 0) {
      return;
    }
    const length = Number(/Content-Length:\s*(\d+)/i.exec(pending.subarray(0, end).toString("ascii"))?.[1] ?? -1);
    if (length < 0 || pending.length < end + 4 + length) {
      return;
    }
    const body = pending.subarray(end + 4, end + 4 + length).toString("utf8");
    pending = pending.subarray(end + 4 + length);
    let message = null;
    try {
      message = JSON.parse(body);
    } catch {
      continue;
    }
    // A body that is valid JSON but no object, as null is, is no message. A failure inside a message goes to the window
    // as an error line. A rejection with no handler would end the host, as Node ends a process on one
    if (message === null || typeof message !== "object") {
      continue;
    }
    received(message).catch((error) => logged(1, [`the host failed on a message: ${String(error?.message ?? error)}`]));
  }
});
process.stdin.on("end", () => process.exit(0));
