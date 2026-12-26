# Security

## Report a problem

Please report a security problem in private, at <https://github.com/furey/freetvbox/security/advisories/new>. Don't post it in Discussions, because everyone can read those.

Say which version you have (Settings › System › About on the TV), what you did and what happened. Leave out passwords, tokens, keys and the serial number of your box.

Freetvbox is one person's project, so a reply can take a few days. Fixes go into the newest version only, and a box updates itself.

## What Freetvbox protects against

Freetvbox is made for a home network that you trust. Nothing on the box should be open to the internet, so never forward a port to it on your router. To reach it when you're out, use [Away from home](https://furey.github.io/freetvbox/away-from-home), which goes through your own Tailscale account.

- **Updates and installers are signed.** The box checks the signature and the hash of every file before it installs an update. The install commands check the signature and the hash of the installer before they run it.
- **The web app and the HTTP API need pairing.** A six-digit code shows on the TV, and the phone, computer or script gets its own token. A page on another website can't put a code on the TV.
- **SSH access is off at first.** Once you turn it on, it takes your own keys. The computer that installed Freetvbox keeps its own key, because repairs and updates from that computer need it.
- **The MCP server for AI apps is off at first.** Each app gets its own key, with a limit on calls and new recordings.
- **The login for other apps, such as Freetvarr, is off at first.** Turn it on under Share recordings and live TV.

## Accepted limits

These follow from the design, so there's no need to report them:

- **The box uses plain `http`.** Somebody who can read the traffic on your home network can read a token or a key.
- **Some pages need no login on the home network.** Any device there can read the status of the box, such as its version, signal and temperature.
- **Sharing with TVs and players has no password.** With sharing on, anyone on your home network can watch your recordings, and live TV if you let Plex and Jellyfin use the tuners.
- **A paired device has a lot of control.** It can change settings and delete recordings. The [Settings lock](https://furey.github.io/freetvbox/parental-controls#settings-lock) adds a PIN.
- **An SSH key gives full control of the box**, as `root`.
- **Service Mode is part of the box.** Anyone who can hold the remote and reach the network cable can open it.
- **The Fetch software under Freetvbox is old.** Freetvbox can't update the system or the libraries that came with the box.
