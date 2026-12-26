---
title: HTTP API
description: Control a Freetvbox from your own scripts, with a first script, the common calls and the errors to expect.
---

# HTTP API

Anything the [web app](/using-web-app) does, your own scripts can do too, because the web app runs on this API. Put the TV on a channel when your alarm goes off, record a show from a shortcut on your phone, or get a warning when the hard drive is nearly full.

The API is always on, but each script has to pair with the box and get a token first.

The box has its own reference with every call, for the version it's running. Open `http://<box-ip>/api` in a browser. The same reference is on GitHub as an [OpenAPI 3.1 file](https://github.com/furey/freetvbox/blob/main/docs/api/web-app.openapi.yaml). The address of your box is on the TV in Settings › System › Developer › HTTP API.

![The HTTP API page on the TV, with the address of the reference.](/screens/settings-http-api.png)

> [!WARNING]<br>
> The API uses plain `http`, so somebody who can read the traffic on your network can read a token. Never open the box to the internet on your router. Use [Away from home](/away-from-home).

## First script

This finds the next showing of a title and offers to record it. It needs Python 3 and nothing else.

1. Save it as `record_next.py`, with the address of your box in the `BOX` line.
2. Run `python3 record_next.py grand designs`.
3. The first time, a six-digit code shows on the TV. Type it in the terminal. If you use the [Settings lock](/parental-controls#settings-lock), type your PIN on the TV first.

```python
import json
import pathlib
import sys
import time
import urllib.error
import urllib.parse
import urllib.request

BOX = "http://YOUR_BOX_ADDRESS"
TOKEN_FILE = pathlib.Path.home() / ".freetvbox-token"

def main():
    title = " ".join(sys.argv[1:]) or "news"
    token = read_token()
    guide = call("GET", "/guide/search?q=" + urllib.parse.quote(title), token)
    names = {channel["uuid"]: channel["name"] for channel in guide["channels"]}
    showings = [event for event in guide["events"] if event["start"] > time.time()]
    if not showings:
        sys.exit(f"No showing of {title!r} in the guide.")
    first = showings[0]
    starts = time.strftime("%a %d %b, %H:%M", time.localtime(first["start"]))
    print(f"{first['title']} on {names.get(first['channel'], '?')}, {starts}")
    if input("Record it? (y/n) ").strip().lower() == "y":
        print(call("POST", f"/guide/events/{first['id']}/record", token)["result"])

def read_token():
    if TOKEN_FILE.exists():
        return TOKEN_FILE.read_text().strip()
    call("POST", "/pair/start")
    pin = input("Type the code on the TV: ").strip()
    token = call("POST", "/pair", body={"pin": pin, "name": "record_next.py"})["token"]
    TOKEN_FILE.touch(mode=0o600)
    TOKEN_FILE.write_text(token)
    return token

def call(method, path, token=None, body=None):
    headers = {"Content-Type": "application/json"}
    if token:
        headers["Authorization"] = f"Bearer {token}"
    else:
        headers["X-Freetvbox"] = "1"
    data = json.dumps(body).encode() if body is not None else None
    request = urllib.request.Request(BOX + "/api/v1" + path, data, headers, method=method)
    try:
        with urllib.request.urlopen(request, timeout=20) as reply:
            return json.load(reply)
    except urllib.error.HTTPError as error:
        sys.exit(f"{error.code}: {json.load(error)['error']}")

main()
```

You'll see something like this:

```text
Grand Designs on ABC TV, Thu 24 Dec, 20:30
Record it? (y/n) y
Recording scheduled
```

The script saves its token in `.freetvbox-token` in your home folder, so you only pair it once.

## Get a token

To pair without that script, ask for a code, read it on the TV, and swap it for a token. The code works once and lasts two minutes.

```sh
BOX=http://<box-ip>
curl -X POST -H "X-Freetvbox: 1" $BOX/api/v1/pair/start
curl -X POST -H "X-Freetvbox: 1" -H "Content-Type: application/json" \
  -d '{"pin":"123456","name":"my script"}' $BOX/api/v1/pair
```

If you have [SSH access](/developer-mode), you can also make one in a terminal on the box:

```sh
host-shell -c '/tmp/sda1/freetvbox/freetvbox-web --new-token my-script'
```

A script can give up its own token with `POST /api/v1/forget`. If you've lost the token, delete its line from `/host/tmp/sda1/freetvbox/web/tokens.txt` over SSH.

## Common calls

Send the token with every call, and send any body as JSON. These examples use two variables:

```sh
BOX=http://<box-ip>
TOKEN=<token>
```

See what the box is doing:

```sh
curl -H "Authorization: Bearer $TOKEN" $BOX/api/v1/status
```

Search the guide, then record a showing by its `id`:

```sh
curl -H "Authorization: Bearer $TOKEN" "$BOX/api/v1/guide/search?q=news"
curl -X POST -H "Authorization: Bearer $TOKEN" $BOX/api/v1/guide/events/<id>/record
```

List the recordings:

```sh
curl -H "Authorization: Bearer $TOKEN" $BOX/api/v1/recordings
```

Put on channel 2. If the box is in standby, it wakes up first:

```sh
curl -X POST -H "Authorization: Bearer $TOKEN" -H "Content-Type: application/json" \
  -d '{"channel":2}' $BOX/api/v1/watch
```

Press a key on the remote:

```sh
curl -X POST -H "Authorization: Bearer $TOKEN" $BOX/api/v1/keys/guide
```

Set the sleep timer to `30`, `60`, `90` or `120` minutes:

```sh
curl -X POST -H "Authorization: Bearer $TOKEN" -H "Content-Type: application/json" \
  -d '{"minutes":60}' $BOX/api/v1/sleep-timer
```

## Power

Use `/power` in a script, not the Power key. The key switches between on and standby, so a second press undoes the first. `/power` takes the state you want, and does nothing if the box is already there:

```sh
curl -X POST -H "Authorization: Bearer $TOKEN" -H "Content-Type: application/json" \
  -d '{"state":"standby"}' $BOX/api/v1/power
```

The TV turns on or off with the box if [TV power](/tv-power) is set up that way. Add `"tv":false` to leave the TV alone.

## Settings

`GET /api/v1/settings` lists the settings by name. Send back only the ones you want to change:

```sh
curl -X PATCH -H "Authorization: Bearer $TOKEN" -H "Content-Type: application/json" \
  -d '{"subtitles":true}' $BOX/api/v1/settings
```

If any value is wrong, nothing changes, and the error tells you which values it takes.

Some settings only change at the TV, and a script gets a `403` for them. For SSH access, that stops a stolen token from opening up the whole box. With Wi-Fi, the resolution, and the remote and Bluetooth set-up, a mistake could leave you with no network, no picture or no remote.

With the [Settings lock](/parental-controls#settings-lock) on, send the PIN before you change a setting, restart the box, pair another device or delete a recording for good:

```sh
curl -X POST -H "Authorization: Bearer $TOKEN" -H "Content-Type: application/json" \
  -d '{"pin":"4821"}' $BOX/api/v1/settings-lock/unlock
```

That lasts until 10 minutes after the last call that needed it. To end it sooner, use `POST /api/v1/settings-lock/relock`. You don't need the PIN for keys, power, the guide, `watch` or setting a recording.

[Parental controls](/parental-controls) have their own route, which takes the PIN with the change:

```sh
curl -X PATCH -H "Authorization: Bearer $TOKEN" -H "Content-Type: application/json" \
  -d '{"pin":"4821","rating_limit":"pg"}' $BOX/api/v1/parental
```

## Errors

An error is JSON with a plain message, such as `{"error":"That programme is already scheduled"}`.

| Status       | What it usually means                                                                               |
| ------------ | --------------------------------------------------------------------------------------------------- |
| `400`        | Something in the call is wrong                                                                      |
| `401`        | No token, or it was removed. Pair again                                                             |
| `403`        | A wrong PIN, locked Settings, a missing `X-Freetvbox` header, or a setting that only the TV changes |
| `404`        | No such call, or the programme or recording is gone                                                 |
| `409`        | Not possible right now, such as a restart during a recording                                        |
| `429`        | Too many wrong codes or PINs. Wait a few minutes                                                    |
| `502`, `503` | Part of the box isn't answering yet. Try again in a few seconds                                     |

## Away from home

The same calls work through [Away from home](/away-from-home), but a token only works at the address where you paired it. Pair your script at the Away from home address before you go.

## Channel list for other apps

An app that takes a playlist and a TV guide by address can use these. They need no token, and work only at home:

| Item           | Address                                  |
| -------------- | ---------------------------------------- |
| Playlist (M3U) | `http://<box-ip>:9981/playlist/channels` |
| Guide (XMLTV)  | `http://<box-ip>:9981/xmltv/channels`    |

IPTV apps are currently untested. To watch in VLC, see [Other screens](/other-screens).

## Port 9990

`freetvboxd`, the main program on the box, has an API of its own on port `9990`. Most of it answers only on the box itself, but these also answer on your home network, which is handy if you're chasing a bad signal:

| Route                | What you get                                                                                                                                                                     |
| -------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `GET /status`        | The version, the tuners, the player and the network                                                                                                                              |
| `GET /signal`        | The strength and quality on each tuner                                                                                                                                           |
| `GET /signal/groups` | The signal and recent errors for each broadcast frequency, with its channels                                                                                                     |
| `GET /lock/<hz>`     | Tunes a free tuner to a frequency, such as `/lock/177500000`, and tells you if it found a signal                                                                                 |
| `GET /apps/tuners`   | What each tuner is doing, for apps such as [Freetvarr](/freetvarr). It needs the login from Settings › Recordings › Share recordings and live TV › Let other apps use recordings |

The full list is on the second tab of `http://<box-ip>/api`.
