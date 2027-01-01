# Security policy

Use the latest published version of Iris. Security fixes target the current release line.

## Report a vulnerability

Use **Security → Report a vulnerability** on GitHub if available. Otherwise ask the maintainer for a private reporting channel without disclosing exploit details publicly. Include the affected version, Windows build, impact and a minimal reproduction with disposable data. Never send credentials, raw process dumps or unredacted command lines.

## Local permissions and data

- Iris runs as the signed-in user and never requests automatic elevation. Windows can deny protected operations.
- Process changes require confirmation. Force termination can discard unsaved data. Offline signature checks cannot establish current revocation status.
- Settings and the recovery copy are local. JSON imports are limited to 64 KiB and eight nesting levels. Images are selected separately.
- Disabled startup entries retain their command strings under `HKCU\Software\Dolores\Iris\DisabledStartup`. Restore any needed entries before uninstalling.
- The public installer is unsigned. Use the official [release page](https://github.com/qvsre/Iris/releases) and compare the SHA-256 digest before installing.
