---
title: Developer tools
description: Use Freetvbox from your AI apps, your own scripts or a terminal, with the MCP server, the HTTP API and SSH access.
---

# Developer tools

If you like to tinker, you can get at the box without the remote. Ask an AI app to record something for you, control the TV from a script, or sign in and have a look around.

Everything is in Settings › System › Developer on the TV, and on the same page of the [web app](/using-web-app).

![The Developer page on the TV, with SSH access, MCP server and HTTP API.](/screens/settings-developer.png)

## Ask an AI app

The MCP server connects the box to AI apps such as Claude, so you can ask for things in your own words:

- "What's on SBS at 8 tonight?"
- "Record every Grand Designs."
- "Is the box full?"

It's off until you turn it on at the TV, and each app gets its own key that you can take away again. An app can't change your parental controls, and it can't delete recordings unless you allow it.

[Set up the MCP server](/mcp-server)

## Write a script

Your own scripts can use the HTTP API, which is what the web app runs on too. Put the TV on a channel when your alarm goes off, record a show from a shortcut on your phone, or hook the box up to your home automation.

The API is always on, but a script has to be paired with the box before it can use it. The box has its own reference with every call, at `http://<box-ip>/api`.

[Get started with the HTTP API](/http-api)

## Sign in to the box

With SSH access you can open a terminal on the box, look at the logs and change things that have no setting. It's off by default, and you sign in with your own key, not a password.

> [!WARNING]<br>
> SSH gives you full control of the box, so a wrong command can break it. Only give access to people and programs you trust.

[Set up SSH access](/developer-mode)

## Build it yourself

The source code is on GitHub. [Building and deploying](/building) shows how to build Freetvbox and put your own version on a box.
