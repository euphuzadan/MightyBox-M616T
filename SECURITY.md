# MightyBox security

## Report a problem

For MightyBox, contact the repository owner privately. Use **Security → Report a vulnerability** in this repository when enabled. If that option is unavailable, request a private contact from the owner without including vulnerability details. Keep reports out of public issues, discussions and upstream support channels.

Say which version you have (Settings › System › About on the TV), what you did and what happened. Leave out passwords, tokens, keys and the serial number of your box.

This is a [source preview](docs/preview.md). No signed MightyBox installer or automatic fixes are currently distributed. The preview CLI refuses all device commands. Do not bypass this guard using upstream tools. Review changes manually and include the Git commit in reports, since different builds can show the same device version. Do not post backups, network configuration, game files or raw device logs.

## Network games

Use a dedicated read-only [SMB account](alpine/mighty-smb.md) on a trusted network. The helper permits SMB 2/3 and does not require encryption. The device stores the saved login in plaintext with root-only permissions. Switching to HTTPS retains that login. The Settings PIN does not protect **Games › Network › Connection settings**. Anyone with access to that menu can change the library source or remove the login.

Use **Forget login** before handing over the device. This removes the saved SMB settings and leaves the HTTPS configuration, cached game and local saves in place. Revoke the account on the server if you lose access to the box. Keep the library and [tuner relay](docs/relay.md) off the public internet.

## Inherited security model

Freetvbox assumes a trusted home network. Never forward a router port to the box. The upstream [Away from home](https://furey.github.io/freetvbox/away-from-home) guide describes remote access through a personal Tailscale account. It does not establish that remote access works on this preview.

- **Software updates and rollback.** The `-mighty` daemon blocks automatic and manual stock software updates. Optional kit downloads and SSH maintenance are separate. [Rollback](docs/updates.md#checks-and-rollback) can still replace files and reboot the box if a previous version exists. Recovery has not been verified for this preview.
- **The web app and the HTTP API need pairing.** A six-digit code shows on the TV, and the phone, computer or script gets its own token. A page on another website can't put a code on the TV.
- **Developer SSH keys are off by default.** The SSH server still runs and accepts existing installer maintenance keys for root access. Turning off developer access leaves those keys active. Protect the computers that hold them.
- **The MCP server for AI apps is off at first.** Each app gets its own key, with a limit on calls and new recordings.
- **The login for other apps, such as Freetvarr, is off at first.** Turn it on under Share recordings and live TV.

## Accepted limits

These follow from the design, so there's no need to report them:

- **The local web app and API use plain HTTP.** Somebody who can read this traffic on your home network can read a token or a key. The network game library's HTTPS setting applies only to its own requests.
- **Some pages need no login on the home network.** Any device there can read the status of the box, such as its version, signal and temperature.
- **Sharing with TVs and players has no password.** Enabling recording sharing allows home network clients to watch shared recordings. Enabling tuner sharing lets allowed clients request live TV, including channels routed to a second TVHeadend instance.
- **A paired device has a lot of control.** It can change settings and delete recordings. The [Settings lock](docs/parental-controls.md#settings-lock) adds a PIN.
- **An SSH key gives full control of the box**, as `root`.
- **Service Mode is part of the box.** Anyone who can hold the remote and reach the network cable can open it.
- **The Fetch software under Freetvbox is old.** Freetvbox can't update the system or the libraries that came with the box.
