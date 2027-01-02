---
layout: home
title: MightyBox RC5

hero:
  name: >-
    <span class="hero-brand"><span class="ftv-wordmark" role="img" aria-label="MightyBox"><span class="ftv-wordmark-free" aria-hidden="true">Mighty</span><span class="ftv-wordmark-box" aria-hidden="true">Box</span></span></span>
  text: >-
    <span class="hero-line-1">RC5 source preview</span><span class="hero-line-2">for the Fetch Mighty</span>
  tagline: >-
    MightyBox builds on James Furey’s Freetvbox v1.0.17 for the M616T.
    RC5 is for code review only. Keep your current software in place.
    Installation and recovery still need hardware testing.
  actions:
    - theme: brand
      text: Review the checklist
      link: /preview
    - theme: alt
      text: About the fork
      link: /forks

features:
  - title: Two Bluetooth controllers
    details: >-
      Compatible games support two players. Both pads control the menus.
      Player 1 can use Xbox shortcuts for saves and rewind.
    link: /controllers
    linkText: See the controls
  - title: Network game saves
    details: >-
      MightyBox keeps saves separate when different games share a filename,
      whether the library uses SMB 2/3 or HTTPS.
    link: /network-saves
    linkText: Review save migration
  - title: Optional tuner relay
    details: >-
      A second TVHeadend server can handle selected streams. The available
      tuners still limit how many programmes you can watch at once.
    link: /relay
    linkText: Check relay settings
---

**Reviewing RC5 requires no device or login.** The desktop app runs in simulator
mode only. The installer CLI accepts only help and version requests. There is
no supported MightyBox installer or automatic update.

RC5 identifies the source revision. The device version remains `1.0.17-mighty`.
Include the Git commit when reporting test results.

The Freetvbox reference pages describe the original software. Its installer can
change a real box. The source checkout omits generated reference videos and
screenshots.
