<p align="center"><img src="assets/otter.png" width="128" height="128" alt="Crowned otter holding a gamepad"></p>
<h1 align="center">Epic Freebie Grabber</h1>
<p align="center">Made by <strong>Otter</strong> · <a href="https://steamcommunity.com/profiles/76561198801078511">Steam profile</a></p>

**Auto-claim free games on the Epic Games Store.** Track mystery game countdowns, switch between accounts and see what each one claimed, all in one Windows app.

Mystery games are easy to miss. You see a countdown, close the store, and by the time you check again the next game has taken its place. Leave the watcher running and it checks the catalog when the timer runs out. Once Epic lists the game as free, the watcher opens its store page, checks the price at checkout and looks for **In Library** before recording the claim.

![Dashboard showing two profiles, a mystery game countdown and Graveyard Keeper in the selected profile's claim history](docs/dashboard.png)

Both screenshots use the app's dashboard with sample profiles and a fixed clock.

## What happens at a giveaway

Say you have two accounts. One already owns *Graveyard Keeper*. The other doesn't.

1. The watcher checks the catalog once per minute for each store country. Accounts in the same country share that request. If a scheduled mystery game hasn't appeared yet, the watcher checks every five seconds for the first three minutes after the reveal.
2. It skips games already in the selected profile's history. If the store shows **In Library** for a game the watcher hasn't seen before, it records that too.
3. On the second account, it waits for the game page to show a signed-in session before selecting **Get**. It checks the title and price at checkout. It recognizes Epic's **Add to library** and **Place Order** screens. The first one requires a separate opt-in, explained below.
4. Once Epic confirms ownership, the game appears under **Claimed games**. A revealed mystery game appears as `Graveyard Keeper (mystery game)`.

You can keep one profile on auto-claim and use **Claim in Epic** on another. Each has its own sign-in session and history. The list covers giveaways the watcher has checked, so you won't see your entire Epic library here.

## Build and run

You'll need 64-bit Windows, PowerShell 7, Visual Studio Build Tools with the MSVC x64 C++ tools, and the Microsoft Edge WebView2 Runtime. The first build downloads the Windows SDK packages, WebView2 SDK and nlohmann/json. You can run the app without the Epic Games Launcher, Python or Node.js.

In PowerShell, run

```powershell
git clone https://github.com/otter-supremacy/epic-freebie-grabber.git
cd epic-freebie-grabber
pwsh -NoProfile -File .\build.ps1
.\EpicWatcher.exe
```

### Keep the watcher on the Windows drive

If your source folder is on a removable drive, copy the built executable to a stable location. After building, exit any running copy and run the following commands from the project folder. They install the app for your Windows user, enable startup at sign-in and launch the tray app. Saved profiles and claim history stay under your user profile.

~~~powershell
$folder = Join-Path $env:LOCALAPPDATA 'Programs\Epic Freebie Grabber'
New-Item -ItemType Directory -Force -Path $folder | Out-Null
$exe = Join-Path $folder 'EpicWatcher.exe'
Copy-Item -LiteralPath .\EpicWatcher.exe -Destination $exe -Force
$setup = Start-Process -FilePath $exe -ArgumentList '--enable-startup' -Wait -PassThru
if ($setup.ExitCode) { throw 'Could not enable startup' }
Start-Process -FilePath $exe -ArgumentList '--background' -WindowStyle Hidden
~~~

## Connect an account

1. Select **Add account**. Give the profile a unique local label, such as `Main`.
2. Enter the two-letter country code for that Epic account. The field defaults to `IN`. Change it if your store uses a different country.
3. Select **Save and sign in**. Sign in directly on Epic's page in the window that opens.
4. Check **Auto-claim free games** for each profile. It's on by default. Turn it off if you prefer to start each claim yourself.
5. Enable **Start with Windows** to launch the watcher in the system tray when you sign in. This setting applies to the current Windows user and uses the executable's current path.
6. Close the dashboard with **X** to keep watching in the tray. Click the tray icon or reopen the executable to see the dashboard. **Check now** requests an extra refresh.

**Exit and stop watching** stops the app until the next launch. To keep it from opening at your next Windows sign-in, clear **Start with Windows** first. The PC must be awake and online to claim a game. The watcher checks again when Windows resumes from sleep.

Task Manager normally shows two `EpicWatcher.exe` processes. One runs the watcher. The other checks that the watcher is responding. If the watcher crashes or misses three 80-second checks in a row, the monitor restarts it in the tray. After three restarts, the monitor stops trying unless the watcher has run for at least 15 minutes between failures. Choosing **Exit and stop watching** stops both processes.

![Add account dialog with a sample profile label and the store country field](docs/add-account.png)

## When Epic asks for confirmation

On a fresh installation, the watcher pauses at **Add to library**. That button includes an age declaration, payment authorization and agreement to Epic's [End User License Agreement](https://www.epicgames.com/store/eula?lang=en-US). Read the terms before allowing the watcher to select it for you.

The current dashboard has no editor for the two optional settings below. To set them, select **Exit and stop watching** and open `%USERPROFILE%\.epic-free-games.sqlite3` in a SQLite editor. Replace `Main` with the exact label you used. Save your changes and restart the app.

**Allow Add to library.** Only run this if you meet the requirements and want to accept the same displayed terms for future free games on this profile.

```sql
INSERT OR IGNORE INTO free_checkout_consent(account)
SELECT name FROM accounts WHERE name = 'Main';
```

**Fill in an age prompt.** You can enter your date of birth directly in Epic each time. If you want the watcher to fill it in, replace `YYYY-MM-DD` with your own date. The database stores this value in plain text.

```sql
INSERT OR REPLACE INTO age_preferences(account, dob)
SELECT name, 'YYYY-MM-DD' FROM accounts WHERE name = 'Main';
```

To remove both preferences for that profile, run

```sql
DELETE FROM free_checkout_consent WHERE account = 'Main';
DELETE FROM age_preferences WHERE account = 'Main';
```

## Multiple giveaways and reminders

The watcher checks each live giveaway in Epic's free games feed for the profile's country. It skips permanently free games without a timed promotion, locked mystery slots and add-ons. If a game needs an age check or its checkout details do not match, the watcher can set it aside while it checks the next game. Look for **Needs attention** on the affected game. Select **Review** when the profile is idle to reopen it.

A sign-in or security check can affect an entire profile. Click a notification for a single active prompt to open the matching Epic window. A combined or outdated notification opens the dashboard. Complete the verification yourself in Epic. Other profiles can keep working. The watcher resumes when Epic confirms access.

Windows plays a chime and shows a notification when the watcher needs help. Reminders repeat every five minutes until the problem clears, the offer expires or you pause auto-claim. Brief network failures retry quietly. After three consecutive failures, the watcher also alerts you about persistent loading problems. Notifications can show the profile label and game title. Windows notification and sound settings affect delivery.

To test the chime and banner without starting a checkout, run the following from the installed app's folder while the watcher is running.

~~~powershell
.\EpicWatcher.exe --test-notification
~~~

## If a claim stalls

| What you see | What to do |
| --- | --- |
| No unlock announced | Epic hasn't supplied a usable mystery game timer. The watcher keeps polling. |
| Sign-in, CAPTCHA or two-factor prompt | Open the Epic window for that profile and complete the prompt. The watcher resumes when Epic clears it. |
| Catalog unavailable | The watcher retries after 10, 20, 40 and then 60 seconds. If Epic rate-limits the catalog, it waits two minutes. |
| Store page or checkout timed out | The watcher retries for that profile and game. The delay starts at 15 seconds and increases to five minutes. Other games can proceed during the wait. |
| Window closed before confirmation | An automatic claim can retry if no order was submitted. To pause it, clear **Auto-claim free games** on that profile. |
| Checkout needs review | Check the title, price and terms. The watcher pauses if it can't verify the order. |
| Waiting for Epic to confirm library ownership | The watcher checks the game page again while the offer is active. It keeps a local record of an uncertain order across restarts to prevent a second submission. If the game stays unconfirmed, check your library and order history in Epic. |
| The watcher stopped restarting | Check the end of `%USERPROFILE%\.epic-watcher.log` for `restart limit reached`. Reopen the app to start a new monitoring session. |

The app uses Epic's catalog and the English storefront in WebView2. Epic can change either one. This is an independent project, and some giveaways may need manual confirmation.

## Local files and privacy

| Path under `%USERPROFILE%` | Contents |
| --- | --- |
| `.epic-free-games.sqlite3` | Profile labels, countries, preferences, pending orders and claim history |
| `.epic-giveaway-profiles\` | WebView2 browser data, including saved sign-ins |
| `.epic-watcher.log` | Store and checkout state changes |

Keep these files private. If you report an issue, share the game title, store country and the step where the app stopped. Remove account details and checkout URLs from screenshots.

## Tests

Run these from the project folder after building. The native tests use an in-memory database. The checkout tests use simulated pages and require Node.js. The recovery test builds a temporary worker and simulates a crash, a freeze and a deliberate exit with shorter timeouts. None of the tests places a live order.

```powershell
$test = Start-Process .\EpicWatcher.exe -ArgumentList '--self-test' -Wait -PassThru
$test.ExitCode  # 0 means the native tests passed
node --test .\checkout.test.cjs
pwsh -NoProfile -File .\test-recovery.ps1
```

## Source guide

| File | Where to look |
| --- | --- |
| [main.cpp](main.cpp) | Windows event loop, scheduling and profile selection |
| [background.h](background.h) | Windows startup and system tray controls |
| [alerts.h](alerts.h) | Windows notifications, chimes and reminder timing |
| [monitor.h](monitor.h) and [test-recovery.ps1](test-recovery.ps1) | Crash and freeze recovery and its isolated test |
| [catalog.h](catalog.h) | Giveaway filters, mystery slots and SQLite records |
| [watcher.h](watcher.h) | Sign-in, retry timing and order confirmation |
| [checkout.h](checkout.h) | Store buttons, age prompts and price checks |
| [dashboard.h](dashboard.h) | Account settings, countdown and history |
| [app.rc](app.rc) and [assets](assets) | Otter logo and Windows icons embedded in the executable |
| [build.ps1](build.ps1) | Compiler flags and dependency versions |
| [tests.h](tests.h) and [checkout.test.cjs](checkout.test.cjs) | Native and checkout tests |
