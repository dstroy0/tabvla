# Security

## The CLI IDE

**Impero** `imp` The CLI.
- brain in the split-brain, GUI LTO builds this binary into itself
- uses the network (if enabled)
- calls lsp that use the network (if enabled)
- calls various other services that use the network (if enabled)
- manipulates the filesystem

## The GUI IDE

**TABVLA** `tab` The GUI.
- you drive: keyboard and mouse in the window itself, a separate terminal that calls tab <thread>, xterm to one or many.
- 1:1 capabilities:features with Impero

## Reporting

Open a private security advisory at <https://github.com/dstroy0/tabvla/security/advisories/new>, or email dquigg123@gmail.com.

This is research maintained by one person. There is no patch schedule. Fixes land on `main`.

**Author:** dstroy0 (Douglas Quigg) <dquigg123@gmail.com>
