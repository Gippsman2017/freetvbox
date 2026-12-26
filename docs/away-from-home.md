---
title: Away from home
description: Use the Freetvbox web app on your phone when you're out, through your own free Tailscale account.
---

# Away from home

Remembered a show while you're out? With Away from home turned on, you can open the [web app](/using-web-app) from anywhere and set it to record. Everything else in the web app works too, just as it does at home.

It uses Tailscale, a service that sets up a private connection between your phone and the box. It's free for personal use.

You'll need:

- a Tailscale account, which you can make at [tailscale.com](https://tailscale.com) with your Google, Apple or Microsoft login
- the Tailscale app on your phone, signed in to that account
- an internet connection for the box at home

## Set it up

Do all of this at home, in front of the TV.

1. On the TV, open Settings › Network › Away from home and choose On. The first time, the box has to download a few things.
2. Scan the code on the TV with your phone.
3. Sign in to the Tailscale account that you use on your phone, then choose Connect. The TV shows an address such as `http://freetvbox-1a2b`.
4. With the Tailscale app turned on, open that address in your phone's browser.
5. Choose "Show a code on the TV" and type the code into your phone.

![The Sign in to Tailscale page on the TV, with a code to scan.](/screens/away-sign-in.png)

![Away from home turned on, with the address to open on your phone.](/screens/away-from-home.png)

You have to pair your phone here even if you've already paired it at home, because this is a different address. Add it to your home screen so it's easy to find when you're out.

Tailscale signs the box out after 180 days, and then you have to scan a new code on the TV. To stop that, open the [Tailscale admin console](https://login.tailscale.com/admin/machines), choose the box, then choose Disable key expiry.

## Use it when you're out

Turn on the Tailscale app and open the same address. Setting a recording uses next to no data, but downloading one can use a lot, so save that for Wi-Fi.

To add another phone while you're out, open the web app on one that already works. Go to Settings › Network › This device, choose "Pair another device", and scan the code with the new phone. It needs the Tailscale app and your account as well.

If you look after a parent's box, you can add it to the same Tailscale account. Each box gets its own address.

## Who can reach the box

Only devices signed in to your Tailscale account can reach the box, and they still have to be paired with it. All they get is the web app, and nothing on the box is open to the internet.

## Turn it off

On the TV, open Settings › Network › Away from home and choose Off. The box stays signed in to Tailscale, so you can turn it on again without the code.

To sign the box out as well, press Yellow ● on that page and choose Sign out. If it still shows in the [Tailscale admin console](https://login.tailscale.com/admin/machines), remove it there.

## Problems

| Problem                                      | Try this                                                                                                                                         |
| -------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------ |
| The TV says "Setup did not finish"           | Check the box's internet connection, then choose On again                                                                                        |
| The page won't open on your phone            | Check that the Tailscale app is on and uses the same account as the box. If it does, the box may be switched off, signed out or without internet |
| The TV says "Sign in" next to Away from home | Tailscale signed the box out. Open Away from home on the TV, choose On and scan the code                                                         |
| It worked at home, but now it wants a code   | Away from home has its own address, so pair the phone there too                                                                                  |
