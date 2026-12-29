# The command line's tests

The harness builds the command line and runs its suites:

```sh
python utils/test/harness.py cli test                 every suite
python utils/test/harness.py cli test pg mysql        the suites you name
```

Some suites sign in to real servers: `test_db_servers`, `test_pg`, `test_mysql`, `test_ipp` and `test_ipp_jobs`. They need PostgreSQL, MySQL, MariaDB, an ssh server and a CUPS print server. The remote mode's suites also need a container that holds `imp`. The harness starts all six as containers of your own Docker:

```sh
python utils/test/harness.py services up       start the servers, and wait until each one answers
python utils/test/harness.py services status   show each server and its state
python utils/test/harness.py services down     remove the servers and their passwords
```

Each server listens on 127.0.0.1 only, on a port above the usual one. Thus the servers do not touch a database of your own. The harness makes the passwords and the ssh key at the first `up`, and keeps them in `build/services`. Only you can read that folder.

`cli test` finds the servers that run and tells the suites where they are. You set nothing yourself. The `imp` container shows the `imp` that `cli build` made. Build it before `up`.

The remote mode's suites also sign in to a far host over ssh, on port 22. Docker cannot give that port. Thus you name the host in `build/harness/remote_tests.json`. The host can be your own machine:

```json
{"host": "you@127.0.0.1", "imp": "/home/you/tabvla/build/cli/aarch64-unknown-linux-gnu/imp", "tree": "/home/you/tabvla"}
```

The CLI signs in with your key `~/.ssh/id_ed25519`. The host must take that key, and `~/.ssh/known_hosts` must know the host's own key. `cli test` reads the file and tells the suites. On Windows, `"wsl"` and `"wsl_imp"` name a WSL distribution and the path of `imp` in it.

A suite skips each check whose server or tool is not there, and says why. The doctor collects those reasons from the last `cli test`, looks at your machine, and tells you what to install or start:

```sh
python utils/test/harness.py doctor
```

These are the usual causes:

| The skip says | What to do |
| --- | --- |
| `TABVLA_PG_PASSWORD names no password` | `harness.py services up` |
| `no ssh or password is named for the tests` | `harness.py services up` |
| `TABVLA_CUPS names no server` | `harness.py services up` |
| `TABVLA_REMOTE_TEST_DOCKER and TABVLA_REMOTE_TEST_DOCKER_IMP name no container` | `harness.py services up imp` |
| `TABVLA_REMOTE_TEST_HOST ... name no far tree` | name the far host in `build/harness/remote_tests.json` |
| `no Python with pytest on this machine` | install pytest for the first `python3` on your PATH |
| `no keychain on this machine` | on Linux, install `secret-tool` (package `libsecret-tools`) and run a Secret Service, such as GNOME Keyring |

The servers need Docker with Linux containers. On Linux, add yourself to the `docker` group once (`sudo usermod -aG docker $USER`), and then log in again.
