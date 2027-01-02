---
title: FAQ
description: Answers to common questions about Freetvbox and the Fetch Mighty.
---

# FAQ

> **Freetvbox reference only.** MightyBox RC5 is a [source preview](preview.md). No MightyBox installer, automatic update or verified recovery procedure is available. Do not use upstream tools on a MightyBox installation.

## Which Fetch boxes does it work on?

Only the Fetch Mighty with model number `M616T`. There's a newer Mighty, the `M681T`, and it won't work on that one or on a Mini.

To check, open Menu › Settings › Device Info on the TV while the box still runs the Fetch software. If the box no longer gets that far, look for the model number on its label. The installer also checks the box before it changes anything, and stops if it's the wrong one.

A box from Optus or another provider should work if it's an `M616T`, because Freetvbox doesn't use the provider's software or account. I haven't tested one. [Check that it's yours](#is-my-box-mine-to-change) first.

## Do I need a Fetch account?

No. You don't need a Fetch account or a subscription. If you still have an account, [close it first](#does-my-fetch-account-have-to-be-closed).

## Does my Fetch account have to be closed?

Yes. Freetvbox is only for boxes with a closed Fetch account. While an account is open, Fetch's terms limit changes to the box software, even if you own the box. A paused or suspended account isn't the same as a closed one, so check with Fetch or your provider if you're not sure.

If your old Fetch login shows "User is disabled", the account is already closed.

Save anything you need from Fetch before you close the account, because you may not be able to get it back. Freetvbox can still [bring in your Fetch recordings](/install#fetch-recordings) afterwards.

If your box [doesn't show "Welcome to Fetch"](/service-mode#no-welcome-screen) when it starts, you may not be able to install yet.

## Can I install over Wi-Fi?

No, you need a network cable between the box and your router for the install. The box's Wi-Fi is off in Service Mode, so the cable is the only way your computer can reach it. Your computer can stay on Wi-Fi.

If your router's nowhere near the TV, you don't need a long cable. Put the box in [Service Mode](/service-mode) at the TV, then switch it off and carry it to the router. Plug in its power and the network cable there, switch it on, and wait a minute before you click **Find it for me** in the installer. The box doesn't need the TV or the remote after that, and the installer shows each step. With no aerial there, choose **Install without TV channels** and look for channels once the box is back at the TV.

Once Freetvbox is on the box, you can use Wi-Fi and put the cable away. If Fetch was already on your Wi-Fi, the box joins it again by itself. Otherwise you choose your network in Settings › Network › Wi-Fi.

The cable goes from the port labelled INTERNET on the back of the box to any free LAN port on your router. [Connect the box](/install#_1-connect-the-box) has the steps.

A network switch or a mesh Wi-Fi unit with an Ethernet port should work too, as long as it's on the same home network as your computer. That's currently untested, so if the installer can't connect after you [type the address from the TV](/service-mode#find-the-box), plug the box into the main router for the install.

If you don't have a cable, look in the box your modem or router came in. Otherwise, any standard Ethernet cable will do, such as Cat 5e or Cat 6. Officeworks, JB Hi-Fi and Bunnings sell them. Measure the distance first, because the box has to be near your TV and aerial while the cable reaches the router.

## Does it need the internet?

You need it for the install. After that, TV, the guide and recordings all come through the aerial, so they work without it. The internet adds channel logos, programme pictures, updates, [streams](/your-streams) and [Away from home](/away-from-home).

## Does it work without an aerial?

Yes, for games, videos on USB and your own TV and radio streams. There are no TV channels, guide or recordings from TV until you connect an aerial and scan. See [No aerial](/install#no-aerial).

## Can I use 4K?

Freetvbox doesn't have a 4K setting, because it wouldn't make anything sharper. Free-to-air TV in Australia is HD at best, and the box's menus only go up to 1080p. It can send a 4K picture to your TV, but it would just be stretching the same 1080p picture to fit.

Fetch used 4K for movies from its store and apps like Netflix, which aren't part of Freetvbox. If you have your own 4K videos, try the USB port on your TV for now.

## What happens to my Fetch recordings?

They stay on the hard drive. The installer can bring them into Freetvbox, and an uninstall moves them back. See [Fetch recordings](/install#fetch-recordings).

## How do I get the space back from old Fetch recordings?

Open the installer, click **Freetvbox is already on my box** and choose **Delete old Fetch recordings**. It works for recordings that a previous owner left on the box too. See [Old Fetch recordings](/recordings#old-fetch-recordings).

## Can I go back to Fetch?

Yes. The Fetch software stays on the box, and an [uninstall](/uninstall) starts it again. To use the Fetch service you need a subscription, and a box that Fetch has cancelled may stay cancelled, so [read this first](/uninstall#before-you-start).

## Can I try somebody else's version?

Yes, and I'd encourage it. Other people can take the code and make their own version, called a fork. [Forks](/forks) has what to check first and how to come back.

## Is my box mine to change?

If you bought your Fetch box outright, from a shop, from Fetch, or from your internet provider, the hardware belongs to you.

Some internet providers supplied boxes on hire instead, and asked for them back when the service ended. If your bills showed a monthly box hire charge, or your plan summary mentioned a non-return fee, check with that provider before you install Freetvbox.

If you still pay for the box in monthly instalments, the provider terms we have read pass ownership to you only after the last payment.

Your Fetch account also has to be [closed](#does-my-fetch-account-have-to-be-closed), because an open one comes with Fetch's terms, which limit changes to the box software.

To check how you got the box:

1. Find the receipt. A shop receipt shows a sale.
2. Check old bills. A one-off charge for the box, or fixed repayments, means you bought it. A monthly box hire or rental charge means the provider owns it.
3. Read your plan summary or terms. A non-return fee, or a clause that says the box must go back, means the provider expected it back.
4. Check the emails from when you cancelled. A return label or a warning about a non-return fee means the same.

A provider's name or logo on the box or its start-up screen shows who supplied the box, not who owns it.

> [!NOTE]<br>
> This answer comes from the published terms of Fetch and of internet providers. It is not legal advice.

## Can I install on a box with the newest Fetch firmware?

Yes, as far as I know. Somebody has installed it on a box with Fetch 4.9 (Jervis Bay), the update from November 2026. Freetvbox doesn't run on the Fetch firmware at all.

The catch is [Service Mode](/service-mode). You press those keys while the Fetch firmware is starting, and a future Fetch update could take them away. I haven't heard of one that has.

So until you install, keep the box off the internet so it can't download an update. The easiest way is to leave it switched off at the wall.

## Can I install over PhoenixDVR?

It should work, but it's currently untested. Take the PhoenixDVR USB stick out first and keep it out. Your PhoenixDVR recordings stay on the hard drive, but Freetvbox won't list them. See [Move from PhoenixDVR](/from-phoenix).

## What happens if the hard drive fails?

You lose the recordings, the settings and Freetvbox itself, because they're all on it. The box checks the drive every hour and warns you on the TV when it's wearing out. See [Failed hard drive](/hard-drive).

## Terms and the law

- From the aerial, Freetvbox receives only unencrypted free-to-air broadcasts. It can't open pay TV or copy protected streams.
- Install it only on a box that you own, and only after its Fetch account is closed.
- A change to the box software may breach the terms of a Fetch or Telstra service. You install Freetvbox by your own choice.
- Recordings are for your own household.
- Freetvbox comes with no console games. Add only games that you have the right to play.
