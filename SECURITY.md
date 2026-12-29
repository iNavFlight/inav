# Security Policy

**Please report security vulnerabilities _privately_ via the [INAV Discord Server](https://discord.gg/peg2hhbYwN).**

## Supported Versions

INAV firmware uses semantic (`MAJOR.MINOR.PATCH`) versioning, i.e., `9.1.0` or `10.0.0-RC1`.  We provide security support for the **most recent major release**. Security fixes
are made on `master` and backported to each supported series as point releases.

| Version                   | Security support                             |
| ------------------------- | -------------------------------------------- |
| `9.1.x`                   | ✅ Supported                                 |
| `9.0.x`                   | ✅ Supported                                 |
| `8.x.x` and older         | ❌ Not supported                             |

Older releases are no longer maintained -- users requiring INAV firmware with upstream security support must upgrade to a supported release.

## Security Scope - What not to report

Most the the "security" reports we get assume as a pre-requisite that the attacker would need to have control of the system BEFORE attacking it. If you're considering filing an issue that says "if an attacker plugs in a USB cable to their FC and sends MSP commands ..." that's probably not a security issue. Someone who can flash the FC or control the RC link (ie the pilot) can crash the aircraft-- that is intended behavior. Please do not file a security issue saying that the pilot can control the aircraft.

If you find that the pilot can trigger a buffer overflow or similar, that is a reliability bug, to be handled like any other bug.
