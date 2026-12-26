# api

Two HTTP APIs control a Freetvbox. Each has an OpenAPI 3.1 file in this folder.

| File                                                 | Server          | Port   | Reach                                                      |
| ---------------------------------------------------- | --------------- | ------ | ---------------------------------------------------------- |
| [`web-app.openapi.yaml`](web-app.openapi.yaml)       | `freetvbox-web` | `80`   | Any device on the LAN with a pairing token.                |
| [`freetvboxd.openapi.yaml`](freetvboxd.openapi.yaml) | `freetvboxd`    | `9990` | LAN routes from any machine; box-only routes from the box. |

## Contents

- [Choose an API](#choose-an-api)
- [Pairing](#pairing)
- [SSH access](#ssh-access)
- [Examples](#examples)
- [Known issues](#known-issues)
- [Linting](#linting)

## Choose an API

Use the web app API first. It needs a token and covers status, remote keys, screenshots, the guide, scheduled recordings, finished recordings, developer keys, power, settings, restart, the guide update, the sleep timer, reminders, favourite channels, audio tracks, and playing a channel or a recording on the TV. The published page is [HTTP API](https://furey.github.io/freetvbox/http-api).

Use freetvboxd for what the web app API lacks: the video screenshot, tuner lock tests, the timeshift stream, and the overlay mode. The routes `/key/`, `/overlay/`, `/screenshot.bmp`, `/screenshot-video.bmp`, `/mux/`, `/pair/`, `/timeshift/`, `/developer`, `/refresh/`, and `/audio` answer only from the box itself. `/status`, `/signal`, `/network`, `/wifi/scan`, and `/lock/` answer on the LAN with no token.

## Pairing

Pair once, then reuse the token.

1. Send `POST /api/v1/pair/start` with the header `X-Freetvbox: 1`. The TV shows a six-digit code for two minutes.
2. Read the code from the TV.
3. Send `POST /api/v1/pair` with the code and the header `X-Freetvbox: 1`. The reply holds the token.
4. Send the token on every later call as `Authorization: Bearer <token>`.

A code works once. After five wrong codes in five minutes, pairing stops for every device until the five minutes end. To remove a token, send `POST /api/v1/forget` with it.

## SSH access

SSH access lets an agent sign in to the box with SSH. It is off by default, and only the TV turns it on (Settings › System › Developer › SSH access).

1. Turn on SSH access on the TV.
2. Add the agent's public key with `POST /api/v1/developer/keys`.
3. Sign in with `ssh root@<box-ip>`.
4. Run `curl http://127.0.0.1:9990/...` on the box to reach the box-only routes.

The LAN reaches a box-only route only over SSH, with SSH access on. A direct request from the LAN gets `403` with `Only from the box itself`.

## Examples

Set the address and token once.

```sh
BOX=http://<box-ip>
TOKEN=<token from pairing>
```

Read the box status (version, tuners, network, disk).

```sh
curl -H "Authorization: Bearer $TOKEN" $BOX/api/v1/status
```

Press the TV Guide key.

```sh
curl -X POST -H "Authorization: Bearer $TOKEN" $BOX/api/v1/keys/guide
```

Take a screenshot of the UI layer.

```sh
curl -H "Authorization: Bearer $TOKEN" -o screen.bmp $BOX/api/v1/screen.bmp
```

List finished recordings. Each entry has a `uuid`.

```sh
curl -H "Authorization: Bearer $TOKEN" $BOX/api/v1/recordings
```

Find a programme in the guide. Each event has an `id`; read the window with `from` and `to` in Unix seconds, up to 26 hours.

```sh
curl -H "Authorization: Bearer $TOKEN" "$BOX/api/v1/guide?from=$(date +%s)&to=$(( $(date +%s) + 7200 ))"
```

Schedule a recording from the guide. Replace `1611` with an event `id`. The reply is `{"result":"Recording scheduled"}`. Use `/record-series` for a series, and `GET /api/v1/scheduled` to list what is set.

```sh
curl -X POST -H "Authorization: Bearer $TOKEN" $BOX/api/v1/guide/events/1611/record
```

Take a screenshot of the video picture. This is a box-only route, so run it on the box through SSH, then copy the file off.

```sh
ssh root@<box-ip> 'curl -s http://127.0.0.1:9990/screenshot-video.bmp' > video.bmp
```

To delete a finished recording, send `DELETE /api/v1/recordings/<uuid>`. To cancel an upcoming one, send `POST /api/v1/scheduled/<uuid>/cancel`.

## Known issues

A later release can change these, so do not rely on them.

| Area                  | Behaviour today                                                                                                                                                                   |
| --------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Wrong method          | freetvboxd answers `404` with `GET only` for a wrong method on a known route, where `405` fits.                                                                                   |
| Query strings         | freetvboxd matches the request line with fixed patterns. An extra or reordered parameter returns `404`.                                                                           |
| Side effects on `GET` | `GET` on `/key/`, `/audio/<index>`, `/overlay/`, `/pair/show`, `/pair/hide`, and `/refresh/schedule` changes state.                                                               |
| Clock setting         | `settings.clock` is a string (`"12"` or `"24"`) in freetvboxd `/status`, and a number in the web app guide.                                                                       |
| Signal scale          | `/signal` returns raw `strength` and `quality` (about ten times the percent). `/status` `sensors.signal_percent` and `sensors.quality_percent` return percent.                    |
| Flag types            | Flags are `0` or `1` integers (`standby`, `sensors.tv.connected`, `sensors.disk.passed`) in most places and booleans in `developer`. `sensors.disk.checked` is `-1`, `0`, or `1`. |

## Linting

Run `npx @redocly/cli lint docs/api/web-app.openapi.yaml docs/api/freetvboxd.openapi.yaml` from the repository root. The file `redocly.yaml` in this folder switches off the rule that every operation needs a `4XX` response.
