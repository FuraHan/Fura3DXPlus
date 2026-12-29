# Android setup (no PC needed)

This builds the game on your phone or handheld, from your own copy of the game. Have a PC? The PC setup is quicker: see the README.

## Before you start

- An Android 9 or newer device, about **15 GB free**, and a **charger**.
- The game's files (it should be a folder with `main` and `data` inside) copied onto the device, for example into `Download`.
  Have both the Japan and Export versions? Copy both.

## Step 1: Get Termux

Download Termux from [F-Droid](https://f-droid.org/packages/com.termux/) or [GitHub](https://github.com/termux/termux-app/releases)
(the `arm64-v8a` file). **Not from Google Play.**

Then, in Android's settings, set Termux's battery use to **Unrestricted**, so it doesn't stop halfway.

## Step 2: Run the setup

Open Termux, paste this line, and press Enter:

```sh
curl -fsSL https://raw.githubusercontent.com/FuraHan/Fura3DXPlus/main/setup-termux.sh | bash
```

- Tap **Allow** when it asks to see your files.
- Choose the edition. **Full** has every feature. **Lite** is Super3DX+ with only the fixes for each platform. **Mini** and **Micro** are the same two with
  smaller data (about 0.5 GB instead of 3), and experimental.
- It finds your game folder by itself. With both versions on the device it asks what you want: English with the three Gemballa cars, English without them,
  or Japanese.
- Leave it plugged in. The first time takes about half an hour.

## Step 3: Install the app

When it's done, it opens the installer. If Android asks which app to use, pick **Package installer** (not Termux). Then tap **Install**, then **Open**.

The first start takes a minute or two.

## Updating

Run the same line again. It takes the newest release and offers a menu:

| Choice | What it does |
|---|---|
| Update it | The same edition and game as last time. Only what changed is made again. Your saves are kept |
| Another edition or another game | Asks the questions of the first time again. Each edition is an app of its own, with its own save |
| Free some space | Shows how big each part is and what happens without it, and deletes the one you choose |
| Remove everything | Deletes what the setup made in Termux, after you type `yes`. The installed app, its saves and the signing key stay |

Without a connection it carries on with the version that is there.

### Options

Write them after `| bash -s --`, for example `| bash -s -- --edition mini`:

- `--edition full`, `lite`, `mini` or `micro`: no question about the edition. `--lite` is short for `--edition lite`.
- `--main`: the code as it is now instead of the newest release, for testing.
- a folder: your game, if it is not found by itself.

## Japan version to English

You need an Export copy of the game too. Copy it onto the device and run the setup again. The app keeps the same name,
so it updates in place and keeps your save. Export your save first (**GAMEPLAY > SAVE DATA**) as a backup.

## Something went wrong?

- **It stopped, or Termux closed:** Termux's battery use isn't Unrestricted (step 1). Fix that and run the line again. It carries on where it stopped.
- **"No game folder found":** type the folder's path when it asks, for example `/sdcard/Download/WMMT3DX`.
  The folder must have `main` and `data` inside.
- **"App not installed":** you have a copy of the app that was built on a PC. Export your save, uninstall that app, then install this one.
- **Don't delete the `Fura3DXPlus` folder** on your device's storage: it holds the key that lets updates install over your app.
- Anything else: [open an issue](https://github.com/FuraHan/Fura3DXPlus/issues) and attach the log. The setup tells you where it is.
