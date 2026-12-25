# Security

## Reporting a vulnerability

Report it privately, with "Report a vulnerability" in the repository's Security tab. Do not open a public issue. Give the version (Settings › About) and the steps to reproduce it.

## Supported versions

Only the latest version is supported. An installed Fae updates itself once a day (0.3.2161 does not: install the latest release by hand). Each update is signed; the private key is kept outside this repository and outside GitHub.

## Scope

- the program `fae.exe` and the files shipped with it;
- the profile's data: passwords, sessions, history, settings;
- the local bridge to the Hermès agent.

Out of scope: the Microsoft Edge WebView2 engine, websites, uBlock Origin Lite and the extensions you install. Report their vulnerabilities to their authors.
