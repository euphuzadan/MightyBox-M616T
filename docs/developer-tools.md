---
title: Developer tools
description: Use MightyBox from your AI apps, your own scripts or a terminal with the MCP server, the HTTP API and SSH access.
---

# Developer tools

> **MightyBox RC4 is a [source preview](preview.md).** You can review the tools locally without pairing a device or supplying credentials. The interfaces below can change a running box.

On an existing development box, open Settings › System › Developer on the TV or in the [web app](/using-web-app). Here you can manage AI app access, review the HTTP API and add SSH keys.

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

Most web app API calls require a pairing token. The box serves its own reference at `http://<box-ip>/api`. You can read the same OpenAPI descriptions in `docs/api/` in the source checkout.

[Get started with the HTTP API](/http-api)

## Sign in to the box

SSH lets you open a terminal and read logs on the box. Developer keys are off by default. The SSH server still accepts authorised maintenance keys from an existing installation.

> [!WARNING]<br>
> SSH gives you full control of the box, so a wrong command can break it. Only give access to people and programs you trust.

[Set up SSH access](/developer-mode)

## Build it yourself

See the [build notes](/building) and [preview checklist](/preview) for local testing. The source preview does not provide a supported installation path.
