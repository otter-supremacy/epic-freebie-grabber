# Epic Freebie Grabber

**Auto-claim free games on the Epic Games Store.** Track mystery game countdowns, switch between accounts and see what each one claimed, all in one Windows app.

Mystery games are easy to miss. You see a countdown, close the store, and by the time you check again the next game has taken its place. Leave the watcher running and it checks the catalog when the timer runs out. Once Epic lists the game as free, the watcher opens its store page, checks the price at checkout and looks for **In Library** before recording the claim.

![Dashboard showing two profiles, a mystery game countdown and Graveyard Keeper in the selected profile's claim history](docs/dashboard.png)

Both screenshots use the app's dashboard with sample profiles and a fixed clock.

## What happens at a giveaway

Say you have two accounts. One already owns *Graveyard Keeper*. The other doesn't.

1. The watcher checks the catalog once per minute for each store country. Accounts in the same country share that request.
2. It skips games already in the selected profile's history. If the store shows **In Library** for a game the watcher hasn't seen before, it records that too.
3. On the second account, it selects **Get** and checks the game title and price. It recognizes Epic's **Add to library** and **Place Order** screens. The first one requires a separate opt-in, explained below.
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

## Connect an account

1. Select **Add account**. Give the profile a unique local label, such as `Main`.
2. Enter the two-letter country code for that Epic account. The field defaults to `IN`. Change it if your store uses a different country.
3. Select **Save and sign in**. Sign in directly on Epic's page in the window that opens.
4. Check **Auto-claim free games** for each profile. It's on by default. Turn it off if you prefer to start each claim yourself.
5. Keep the app open. **Check now** refreshes the catalog immediately. Closing the dashboard stops monitoring.

![Add account dialog with a sample profile label and the store country field](docs/add-account.png)

## When Epic asks for confirmation

On a fresh installation, the watcher pauses at **Add to library**. That button includes an age declaration, payment authorization and agreement to Epic's [End User License Agreement](https://www.epicgames.com/store/eula?lang=en-US). Read the terms before allowing the watcher to select it for you.

The current dashboard has no editor for the two optional settings below. To set them, close the app and open `%USERPROFILE%\.epic-free-games.sqlite3` in a SQLite editor. Replace `Main` with the exact label you used. Save your changes and restart the app.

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

## If a claim stalls

| What you see | What to do |
| --- | --- |
| No unlock announced | Epic hasn't supplied a usable mystery game timer. The watcher keeps polling. |
| Sign-in, CAPTCHA or two-factor prompt | Complete the prompt in the Epic window for that profile. |
| Store load failed | The watcher retries after 30 seconds. Repeated failures increase the delay to 15 minutes. |
| Checkout needs review | Check the title, price and terms. The watcher pauses if it can't verify the order. |
| An order is pending | Check your Epic library before trying again. A local record prevents a second automatic submission during the offer, even after a restart. |

The app uses Epic's catalog and the English storefront in WebView2. Epic can change either one. This is an independent project, and some giveaways may need manual confirmation.

## Local files and privacy

| Path under `%USERPROFILE%` | Contents |
| --- | --- |
| `.epic-free-games.sqlite3` | Profile labels, countries, preferences, pending orders and claim history |
| `.epic-giveaway-profiles\` | WebView2 browser data, including saved sign-ins |
| `.epic-watcher.log` | Store and checkout state changes |

Keep these files private. If you report an issue, share the game title, store country and the step where the app stopped. Remove account details and checkout URLs from screenshots.

## Tests

Run these from the project folder after building. The native tests use an in-memory database. The checkout tests use simulated pages and require Node.js. Neither places a live order.

```powershell
$test = Start-Process .\EpicWatcher.exe -ArgumentList '--self-test' -Wait -PassThru
$test.ExitCode  # 0 means the native tests passed
node --test .\checkout.test.cjs
```

## Source guide

| File | Where to look |
| --- | --- |
| [main.cpp](main.cpp) | Windows event loop, scheduling and profile selection |
| [catalog.h](catalog.h) | Giveaway filters, mystery slots and SQLite records |
| [watcher.h](watcher.h) | Sign-in, retry timing and order confirmation |
| [checkout.h](checkout.h) | Store buttons, age prompts and price checks |
| [dashboard.h](dashboard.h) | Account settings, countdown and history |
| [build.ps1](build.ps1) | Compiler flags and dependency versions |
| [tests.h](tests.h) and [checkout.test.cjs](checkout.test.cjs) | Native and checkout tests |
