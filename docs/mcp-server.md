---
title: MCP server
description: Let an AI app on your computer search the TV guide, record programmes and play things on the TV.
---

# MCP server

Connect an AI app such as Claude to the box, and you can ask for things in your own words:

- "Record Channel 9 from 7 to 11 on Friday."
- "What haven't we watched yet?"
- "Do any recordings clash this week?"
- "Put on ABC, and turn it all off in an hour."

MCP (Model Context Protocol) is the standard that AI apps use to connect to other things. The app has to run on a computer on the same home network as the box. Claude in a browser, the Claude phone app and ChatGPT on the web can't reach it, because they connect from the internet.

## Set it up

1. On the TV, go to Settings › System › Developer › MCP server and choose On.
2. On the computer with the AI app, open the [web app](/using-web-app) and go to Settings › System › Developer › MCP server.
3. Type a name for the app, such as `Claude on my laptop`, and choose "Make a key".
4. Pick your app, copy the text and follow the steps below. The text already has your address and key in it, so you don't have to fill in anything.

![The MCP server page on a phone, with two keys and the Make a key button.](/screens/web-settings-mcp-server.png)

> [!IMPORTANT]<br>
> You'll only see the key once. If you lose it, remove it and make a new one.

In the examples below, `YOUR_BOX_ADDRESS` and `YOUR_KEY` stand for your own address and key.

### Claude Desktop

Claude Desktop reaches the box through a small helper program, which needs Node.js.

1. Install Node.js (the LTS version) from [nodejs.org](https://nodejs.org).
2. In Claude Desktop, open Settings › Developer and choose Edit Config.
3. Paste this into `claude_desktop_config.json` and save it:

   ```json
   {
     "mcpServers": {
       "freetvbox": {
         "command": "npx",
         "args": [
           "-y",
           "mcp-remote@0.19.0",
           "http://YOUR_BOX_ADDRESS/mcp",
           "--header",
           "Authorization:${AUTH_HEADER}",
           "--allow-http",
           "--no-oauth"
         ],
         "env": {
           "AUTH_HEADER": "Bearer YOUR_KEY"
         }
       }
     }
   }
   ```

4. Quit Claude Desktop fully, then open it again.

Leave `${AUTH_HEADER}` as it is. If the file already has `mcpServers`, add only the `freetvbox` part inside it.

> [!WARNING]<br>
> Don't use "Add custom connector" in Claude. It connects from the internet, so it can't reach a box in your home.

### Claude Code

Run this in a terminal:

```sh
claude mcp add --scope user --transport http freetvbox http://YOUR_BOX_ADDRESS/mcp --header "Authorization: Bearer YOUR_KEY"
```

Then start Claude Code and type `/mcp`. It should list `freetvbox` as connected.

### Other apps

Most apps that support MCP ask for these:

| Value        | What to type                      |
| ------------ | --------------------------------- |
| Type         | HTTP, also called Streamable HTTP |
| Address      | `http://YOUR_BOX_ADDRESS/mcp`     |
| Header name  | `Authorization`                   |
| Header value | `Bearer YOUR_KEY`                 |

An app that only offers a sign-in page (OAuth) won't work, because the box doesn't have one.

## What an app can do

It can look things up in the guide, your recordings and your own media, and see what's on the TV, including a picture of the screen. It can record a programme, a series or a stretch of time, set reminders and sort out clashes. It can play things, pause, skip, change the volume, set the sleep timer and show a short message on the TV. It can also change favourites and everyday settings such as subtitles, and add a radio or TV stream.

If you're vague, the box doesn't guess. If a title matches more than one programme, it doesn't record anything and tells the app to be more exact, so the app can ask you.

An app can't:

- change parental controls, the kids menu or the Settings lock, or get past a PIN
- see a page that shows a PIN, a code or a password
- delete a recording for good
- change the network or the resolution, install an update or restart the box
- pair a phone, add an SSH key or restore a backup.

While the locked kids menu is open, an app can only change the volume.

### Delete recordings

Apps can't delete anything until you allow it, in Settings › System › Developer › MCP server › Delete recordings on the TV. Then an app can move one recording at a time to Deleted, and you can restore it from there. It can't touch a recording you've protected.

## Remove an app

On the TV, go to Settings › System › Developer › MCP server › Keys, pick the app and press Red ●. You can do it in the web app too, on the MCP server page. The key stops working straight away, and other apps keep theirs.

To stop every app at once, turn the MCP server off. The keys work again when you turn it back on, but you have to allow Delete recordings again.

## Safety

- Treat a key like a password. If somebody else sees it, remove it and make a new one.
- The app and the box talk over plain `http`, so anybody who can read the traffic on your network can read the key. Use this only on a network you trust.
- Never open the box to the internet on your router. Use [Away from home](/away-from-home).
- The app sends what it reads, such as the titles of your recordings, to the company that runs the AI.
- Programme descriptions come from the broadcasters, and the AI reads them. Somebody could hide an order for the AI in one, so check what an app is about to change before you allow it.
- Each key is limited to 60 calls a minute and 20 new recordings an hour.

## Problems

| What you see                                    | What to do                                                                                         |
| ----------------------------------------------- | -------------------------------------------------------------------------------------------------- |
| "Wrong key" or `401`                            | Make a new key, remove `freetvbox` from the app and add it again                                   |
| "No key"                                        | The `Authorization` header is missing. Set it to the word `Bearer`, a space and the key            |
| `404`                                           | Turn on the MCP server at the TV                                                                   |
| `403`                                           | Use the address that the TV shows, not the name of the box                                         |
| `429`                                           | Too many calls or wrong keys. Wait a minute                                                        |
| No reply                                        | Check that the computer is on the home network. If the box has a new address, change it in the app |
| `npx` is not found                              | Install Node.js, then restart Claude Desktop                                                       |
| `Non-HTTPS URLs are only allowed for localhost` | Add `--allow-http` in the Claude Desktop file, as above                                            |
