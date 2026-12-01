# Missing translations

The game's text is in `Media/PRELOAD/FILES/<language>_ME.csv`, one file per language, one `ID|text` line per piece of text. English has 678 lines.
Where a language lacks a line, the port shows the English one.

* **✗**: the language file has no such line.
* **=**: the line is there but is the same as the English one (often on purpose: names, "MENU", "FAQs").
* **Used**: *yes* when a script or layout of the game names the line. A line without it may never be shown.
* **Note**: *removed feature?* marks lines that seem to belong to energy or online features the port takes out (judged from the words).

## Per language

| Language | Lines | Missing | Missing and used | Same as English |
|---|---:|---:|---:|---:|
| Spanish (`es`) | 463 | 215 | 76 | 4 |
| French (`fr`) | 463 | 215 | 76 | 11 |
| German (`de`) | 463 | 215 | 76 | 8 |
| Italian (`it`) | 463 | 215 | 76 | 6 |
| Portuguese (`pt`) | 462 | 216 | 76 | 5 |
| Russian (`ru`) | 463 | 215 | 76 | 3 |
| Japanese (`ja`) | 632 | 46 | 14 | 6 |
| Korean (`ko`) | 463 | 215 | 76 | 2 |
| Chinese (`zh`) | 462 | 216 | 76 | 1 |

## Missing lines per area

| Area | English lines | es | fr | de | it | pt | ru | ja | ko | zh |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| Test line | 1 |  |  |  |  | 1 |  |  |  | 1 |
| Upgrades and power-ups | 26 | 5 | 5 | 5 | 5 | 5 | 5 | 1 | 5 | 5 |
| Characters | 45 | 15 | 15 | 15 | 15 | 15 | 15 | 8 | 15 | 15 |
| Menus, Endless Run, popups | 47 | 30 | 30 | 30 | 30 | 30 | 30 | 2 | 30 | 30 |
| Missions and tips of progress | 102 | 65 | 65 | 65 | 65 | 65 | 65 |  | 65 | 65 |
| Achievements | 65 | 5 | 5 | 5 | 5 | 5 | 5 | 2 | 5 | 5 |
| Dimensions | 18 | 5 | 5 | 5 | 5 | 5 | 5 | 5 | 5 | 5 |
| During and after a run | 18 | 3 | 3 | 3 | 3 | 3 | 3 | 1 | 3 | 3 |
| Settings and store messages | 42 | 2 | 2 | 2 | 2 | 2 | 2 |  | 2 | 2 |
| Energy | 14 | 8 | 8 | 8 | 8 | 8 | 8 | 8 | 8 | 8 |
| Leaderboard | 13 | 4 | 4 | 4 | 4 | 4 | 4 |  | 4 | 4 |
| Offers and announcements | 32 | 6 | 6 | 6 | 6 | 6 | 6 | 6 | 6 | 6 |
| Tutorial | 19 | 11 | 11 | 11 | 11 | 11 | 11 |  | 11 | 11 |
| Intro story | 11 | 10 | 10 | 10 | 10 | 10 | 10 |  | 10 | 10 |
| Hints | 22 | 22 | 22 | 22 | 22 | 22 | 22 |  | 22 | 22 |
| Daily bonus | 12 | 10 | 10 | 10 | 10 | 10 | 10 | 10 | 10 | 10 |
| Missions and quest results | 82 | 7 | 7 | 7 | 7 | 7 | 7 |  | 7 | 7 |
| Weapons | 35 | 7 | 7 | 7 | 7 | 7 | 7 | 3 | 7 | 7 |

## Line by line

### Test line

| ID | English | es | fr | de | it | pt | ru | ja | ko | zh | Used | Note |
|---|---|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|---|
| `ME_TEXT1_00001` | HelloWorld |  |  |  |  | ✗ |  | = |  | ✗ |  |  |

### Upgrades and power-ups

| ID | English | es | fr | de | it | pt | ru | ja | ko | zh | Used | Note |
|---|---|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|---|
| `ME_TXT1_00022` | SUPER VITALITY | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes | removed feature? |
| `ME_TXT1_00023` | INFINITE ENERGY FOR VarName HOURS | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes | removed feature? |
| `ME_TXT1_00024` | SUPER REWIND | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TXT1_00025` | VarName SECOND COOLDOWN FOR VarName1 HOURS | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TXT1_00026` | DARK PRINCE | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  |  |
| `ME_TXT1_00019` | SHOP |  |  | = |  |  |  |  |  |  | yes |  |

### Characters

| ID | English | es | fr | de | it | pt | ru | ja | ko | zh | Used | Note |
|---|---|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|---|
| `ME_TXT3_00033` | FIND ALL THE VarName TOKENS TO UNLOCK THE VarName1 | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TXT3_00034` | RUN WITH THIS CHARACTER! | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TXT3_00035` | FREE TRIAL | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TXT3_00036` | TRY A FREE RUN NOW! | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT3_00031` | SELECT CHARACTER | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TXT3_00032` | CHARACTER CARD | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TXT3_00037` | NEW CHARACTER CARD | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT3_00038` | THE WARRIOR | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  |  |
| `ME_TXT3_00039` | THE IMMORTAL | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  |  |
| `ME_TXT3_00015` | Deja-Vu |  |  |  | = |  |  |  |  |  | yes |  |
| `ME_TXT3_00040` | BREAK ENEMY SHIELDS | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  |  |
| `ME_TXT3_00041` | PHASE WHILE STRAFING | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  |  |
| `ME_TXT3_00042` | INVITE | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | yes | removed feature? |
| `ME_TXT3_00044` | HAVE VarName FRIENDS TO UNLOCK | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | removed feature? |
| `ME_TXT3_00043` | CLAIM | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  |  |
| `ME_TXT3_00045` | CLAIM YOUR CHARACTER | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  |  |

### Menus, Endless Run, popups

| ID | English | es | fr | de | it | pt | ru | ja | ko | zh | Used | Note |
|---|---|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|---|
| `ME_TXT4_00046` | BC | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  |  |
| `ME_TXT4_00047` | AD | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  |  |
| `ME_TXT4_00037` | CURRENT HIGHSCORE | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TXT4_00038` | SCORE MULTIPLIER | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TXT4_00039` | LOGIN TO FACEBOOK | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  | removed feature? |
| `ME_TXT4_00040` | FACEBOOK LEADERBOARD | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes | removed feature? |
| `ME_TXT4_00041` | COMPETE WITH FRIENDS! | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  | removed feature? |
| `ME_TXT4_00042` | BOOSTERS | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TXT4_00043` | DO YOU WANT TO QUIT? | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TXT4_00044` | TURN BACK THE WHEELS OF TIME! | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TXT4_00045` | WELL DONE! | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TXT4_00036` | REWIND REFILL | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TXT4_00035` | DAY VarName | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TXT4_00023` | WEEKLY HUNT | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TXT4_00024` | VarName WHILE RUNNING ON WALLS | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TXT4_00025` | VarName WHILE IN THE AIR | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TXT4_00026` | VISIT THE TREASURY NOW!! | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TXT4_00027` | NEW DIMENSION | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT4_00028` | +VarName MULTIPLIER | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TXT4_00029` | FIND THEM ALL TO WIN CHARACTERS CARDS | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TXT4_00030` | FIND ALL THE ARTEFACTS TO WIN ROYAL REWARDS! | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TXT4_00031` | HUNT ENDS ON VarName | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TXT4_00032` | VarName FREE ATTEMPTS LEFT TODAY | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TXT4_00033` | NEXT HUNT STARTS IN | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT4_00034` | MORE FREE ATTEMPTS IN | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TXT4_00020` | CHARACTER REQUIRED | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TXT4_00021` | SELECT VarName FROM THE CHARACTER STORE | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TXT4_00022` | EARN ORBS IN THE ENDLESS MODE TO PURCHASE VarName | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes | removed feature? |
| `ME_TXT4_00018` | ENDLESS MODE UNLOCKS AFTER COMPLETING QUEST VarName | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TXT4_00019` | WEEKLY HUNT MODE UNLOCKS ON COMPLETING QUEST VarName | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TXT4_00010` | LET'S GO! |  |  |  |  |  |  | = |  |  |  |  |

### Missions and tips of progress

| ID | English | es | fr | de | it | pt | ru | ja | ko | zh | Used | Note |
|---|---|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|---|
| `ME_TXT5_00001` | IN A SINGLE RUN | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00090` | IN THE LUT DESERT COLLECT VarName DAILY CHALLENGE ARTIFACTS | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00091` | CONTINUE THE RUN FOR VarName TIMES | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00092` | SLIDE UNDER VarName OBSTACLES WITH THE CLERIC [IGNORE] | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00093` | UPGRADE REWIND COOLDOWN TO LEVEL VarName | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00094` | COLLECT VarName ORBS WITH MAGNET | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00095` | IN THE CASPIAN FORESTS COLLECT VarName DAILY CHALLENGE ARTIFACTS | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00099` | CHANGE DIMENSIONS VarName TIMES WHILE RUNNING | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TXT5_00100` | IN ONE RUN, CHANGE DIMENSIONS VarName TIMES WHILE RUNNING | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TXT5_00096` | IN A RUN COLLECT VarName ORBS WITH MAGNET | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00097` | IN A RUN, REWIND VarName TIMES | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00098` | IN A RUN, DIE VarName TIMES | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00101` | COVER VarName M IN THE UNKNOWN DIMENSION | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00060` | UPGRADE SCORE DOUBLER TO LEVEL VarName | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00062` | UPGRADE ORB MAGNET TO LEVEL VarName | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00066` | COLLECT VarName DAILY CHALLENGE ARTIFACTS | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00067` | COMPLETE THE DAY VarName CHALLENGE | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00068` | FULLY UPGRADE ALL POWERUPS | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00071` | COMPLETE THE DAY VarName CHALLENGES | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00072` | RUN VarName M WITH THE PRINCE | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00075` | COLLECT VarName CRYSTALS WITH THE PRINCE | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00076` | IN THE UNKNOWN DIMENSION COLLECT VarName GEMS | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00077` | RUN VarName M WITH THE SAVIOUR | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00078` | DON'T BREAK VarName SHIELDS | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00079` | RUN VarName M WITH THE PRINCESS | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00080` | COLLECT TIME RUSH VarName TIMES | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00081` | RUNNING WITH THE PRINCE | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00084` | IN ONE RUN, REWIND VarName TIMES | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00082` | COLLECT VarName GEMS IN THE CARPET RIDE | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00083` | UPGRADE SHIELD TO LEVEL VarName | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00033` | DIE BY FALLING INTO VarName GAPS | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00029` | RUN WITH THE PRINCESS | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TXT5_00030` | USE VarName ENERGY | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes | removed feature? |
| `ME_TXT5_00085` | UPGRADE RUSH TO LEVEL VarName | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00086` | IN A SINGLE RUN, COLLECT TIME RUSH VarName TIMES | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00087` | RUN VarName M WITH THE MAGUS | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00088` | PLAY DAILY FOR VarName DAYS | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00089` | WITH THE SAVIOUR | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00002` | IN THE | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00003` | COLLECT VarName ORBS. | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00004` | Pick Up VarName Score Doublers. | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00005` | Pick Up VarName Magnets. | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00006` | Pick Up VarName Shields. | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00007` | COLLECT VarName DAILY CHALLENGE ARTEFACTS. | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00008` | IN A SINGLE VISIT TO THE CARPET RIDE, COLLECT VarName ORBS. | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TXT5_00009` | COLLECT VarName ORBS IN THE SIDEVIEW. | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00010` | Pick Up The Carpet Ride Power-Up VarName  Times. | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00011` | Jump VarName Times. | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00012` | DASH DOWN WHILE JUMPING VarName TIMES. | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00013` | Slide Under VarName Obstacles. | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00014` | Perform VarName Wall-Runs. | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00015` | Strafe VarName Times. | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00016` | Run For A Total Of VarName m. | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00031` | RUN FOR VarName M IN THE FORTUNE HUNT | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TXT5_00032` | COLLECT VarName FORTUNE CARDS WHILE RUNNING | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TXT5_00017` | GET A SCORE HIGHER THAN VarName . | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00018` | DIE IN THE SIDEVIEW VarName TIMES. | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00019` | GET A MULTIPLIER OF VarName WHILE RUNNING. | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00020` | BREAK VarName SHIELDS. | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00021` | Use Rewind VarName Times. | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00022` | Use Forward VarName Times. | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00023` | Use Headstart VarName Times. | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00024` | Use Skip VarName Times. | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00025` | Use VarName | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00027` | Pay To Instantly Skip | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT5_00028` | MISSIONS |  | = |  |  |  |  |  |  |  |  |  |

### Achievements

| ID | English | es | fr | de | it | pt | ru | ja | ko | zh | Used | Note |
|---|---|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|---|
| `ME_TXT6_00061` | KILL 1000 SKELETON WARRIORS | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TXT6_00062` | KILL 1000000 SKELETON WARRIORS | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TXT6_00063` | HIGH ALTITUDE | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TXT6_00064` | PERFORM VarName JUMP ATTACKS | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | yes |  |
| `ME_TXT6_00065` | PERFORM VarName SLIDE ATTACKS | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | yes |  |

### Dimensions

| ID | English | es | fr | de | it | pt | ru | ja | ko | zh | Used | Note |
|---|---|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|---|
| `ME_TXT7_00001` | DIMENSIONS |  | = |  |  |  |  |  |  |  |  |  |
| `ME_TXT7_00014` | BONE DUNGEONS | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | yes |  |
| `ME_TXT7_00015` | CHALLENGE DIMENSION | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | yes |  |
| `ME_TXT7_00016` | VarName BC | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  |  |
| `ME_TXT7_00017` | VarName AD | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  |  |
| `ME_TXT7_00018` | PALEOLITHIC | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  |  |

### During and after a run

| ID | English | es | fr | de | it | pt | ru | ja | ko | zh | Used | Note |
|---|---|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|---|
| `ME_TXT8_00017` | ARE YOU SURE YOU WANT TO ABANDON THE CHALLENGE? | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TXT8_00016` | VarName UNLOCKED! VISIT CHARACTER STORE TO USE! | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TXT8_00018` | PERFECT STREAK! | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  |  |
| `ME_TXT8_00004` | GET READY |  |  |  |  |  |  | = |  |  | yes |  |

### Settings and store messages

| ID | English | es | fr | de | it | pt | ru | ja | ko | zh | Used | Note |
|---|---|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|---|
| `ME_TXT10_00041` | YOUR REFUND REQUEST HAS BEEN COMPLETED SUCCESSFULLY! | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes | removed feature? |
| `ME_TXT10_00042` | YOU HAVE NO PURCHASES TO BE RESTORED | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes | removed feature? |
| `ME_TXT10_00031` | MENU |  | = |  | = | = |  |  |  |  | yes |  |
| `ME_TXT10_00033` | SHOP |  |  | = |  |  |  |  |  |  |  |  |
| `ME_TXT10_00024` | YES |  |  |  |  |  |  | = |  |  | yes |  |
| `ME_TXT10_00003` | ENGLISH |  | = |  | = |  |  |  |  |  |  |  |
| `ME_TXT10_00004` | SOUND |  |  | = |  |  |  |  |  |  | yes |  |
| `ME_TXT10_00008` | NOTIFICATIONS |  | = |  |  |  |  |  |  |  | yes |  |
| `ME_TXT10_00012` | FACEBOOK | = | = | = | = | = | = |  |  |  | yes | removed feature? |
| `ME_TXT10_00019` | OPTIONS |  | = |  |  |  |  |  |  |  |  |  |
| `ME_TXT10_00021` | EXTRAS | = |  | = |  | = |  |  |  |  | yes |  |
| `ME_TXT10_00035` | TWITTER | = | = | = | = | = | = |  |  |  |  |  |
| `ME_TXT10_00040` | FAQs |  |  | = |  |  |  |  |  |  | yes |  |

### Energy

| ID | English | es | fr | de | it | pt | ru | ja | ko | zh | Used | Note |
|---|---|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|---|
| `ME_TXT12_00007` | OUT OF ENERGY | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | removed feature? |
| `ME_TXT12_00008` | YOU NEED ENERGY TO CONTINUE | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | removed feature? |
| `ME_TXT12_00009` | FREE | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  |  |
| `ME_TXT12_00010` | +VarName ENERGY | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | removed feature? |
| `ME_TXT12_00011` | FULL REFILL | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  |  |
| `ME_TXT12_00012` | REWIND TIME? | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  |  |
| `ME_TXT12_00013` | TURN BACK THE WHEELS OF TIME! | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  |  |
| `ME_TXT12_00014` | WATCH VIDEO | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  |  |

### Leaderboard

| ID | English | es | fr | de | it | pt | ru | ja | ko | zh | Used | Note |
|---|---|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|---|
| `ME_TXT15_00010` | WORLDWIDE | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TXT15_00011` | SCORE | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TXT15_00012` | ORBS | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TXT15_00013` | GEMS | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |

### Offers and announcements

| ID | English | es | fr | de | it | pt | ru | ja | ko | zh | Used | Note |
|---|---|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|---|
| `ME_TXT16_00031` | THANKS FOR UPDATING! | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | removed feature? |
| `ME_TXT16_00032` | HOPE YOU'RE ENJOYING OUR GAME. THANK YOU FOR YOUR CONTINUED SUPPORT! | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  |  |
| `ME_TXT16_00027` | ATTENTION! | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  |  |
| `ME_TXT16_00028` | OFFER EXPIRES | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  |  |
| `ME_TXT16_00029` | LIMITED TIME OFFER! | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  |  |
| `ME_TXT16_00030` | GET STARTED IN STYLE! | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  |  |
| `ME_TXT16_00023` | MESSAGES |  | = |  |  |  |  |  |  |  | yes |  |

### Tutorial

| ID | English | es | fr | de | it | pt | ru | ja | ko | zh | Used | Note |
|---|---|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|---|
| `ME_TXT17_00006` | The Time Vortex Runs Loose Again! You Must Capture It Back Before The Fabric Of Time Unravels! | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT17_00007` | Tap On The Screen To Start The Run | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT17_00008` | Complete Missions To Advance Closer To The Time Vortex | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT17_00009` | Each Run Costs you 1 Sand Rose. Tap on Play To Start. | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT17_00010` | Rewind Time To Save Yourselves | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT17_00011` | Congratulations! You've Completed The Tutorial! You've Unlocked The Time Spiral, The Shop and the Campaign Mode! | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT17_00012` | You've Also Unlocked The Daily Challenge And The Fortune Hunt Mode! | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT17_00013` | We've Refilled Your Sand Roses! Complete Missions To Advance Closer To The Time Vortex! The Fate Of Time Rests In Your Hands... | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT17_00014` | Welcome To The Shop! Buy Some Currency, Upgrade Your Power-Ups, Or Get A New Character! | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT17_00015` | Welcome To The Campaign Menu! Check Your Current Missions, And Manage Your Achievements And Locations! | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT17_00016` | Welcome To The Time Spiral! Check Your Progression And Compare Your Scores Against Your Friends! | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  | removed feature? |

### Intro story

| ID | English | es | fr | de | it | pt | ru | ja | ko | zh | Used | Note |
|---|---|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|---|
| `ME_TXT18_00001` | The Storm Seemed To Be Getting Fiercer With Every Step | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT18_00002` | As If It Was Trying To Hide A Dark Secret | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT18_00003` | It Seemed Alive, Swirling Itself Around The Prince | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT18_00004` | Pulling Him In | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT18_00005` | Deep Into The Void... | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT18_00006` | To The Very Source | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT18_00007` | Where The Turmoils Of Time Had Been Locked Away Forever | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT18_00008` | Untouched By Mortal Hands | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT18_00009` | but Fate Played A Very Different Card | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT18_00010` | The Card Of Chaos... | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT18_00011` | © 2015 Ubisoft Entertainment. Based on Prince of Persia® created by Jordan Mechner. Prince of Persia is a trademark of Waterwheel Licensing LLC in the US and/or other countries used under license. | = | = | = | = | = | = | = | = | = | yes |  |

### Hints

| ID | English | es | fr | de | it | pt | ru | ja | ko | zh | Used | Note |
|---|---|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|---|
| `ME_TXT19_00001` | EXPLORE THE UNIQUE AND DIFFERENT TIME POWERS OF THE VARIOUS CHARACTERS. | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT19_00002` | WANT TO MAXIMIZE YOUR POTENTIAL? UPGRADE YOUR POWER-UPS FROM THE SHOP! | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT19_00003` | INCREASE YOUR SCORE MULTIPLIER BY COMPLETING MISSIONS! | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT19_00004` | POCKET MORE BONUS GEMS ON COMPLETING ACHIEVEMENTS! | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT19_00005` | REWIND TIME TO GET OUT OF STICKY SITUATIONS! | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT19_00006` | GLORIOUS REWARDS AWAIT YOU ON COMPLETING THE DAILY CHALLENGE! | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT19_00007` | SURVIVE LONGER BY UPGRADING YOUR SHIELD! | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT19_00008` | THE FASTER YOU RUN, THE FURTHER YOU JUMP! | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT19_00009` | KEEP YOUR EYES OPEN! YOU CAN ONLY WALL-RUN ON CERTAIN WALLS! | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT19_00010` | ACCELERATE YOUR SCORE EARNED BY UPGRADING YOUR SCORE DOUBLER. | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT19_00011` | INCREASE YOUR TOTAL ENERGY POOL BY UPGRADING IT FROM THE STORE. | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  | removed feature? |
| `ME_TXT19_00012` | LEAVE OTHERS BEHIND BY USINGA HEADSTART IN YOUR RUN! | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT19_00013` | THE TIME SPIRAL SHOWS YOU WHERE YOUR FRIENDS STAND IN COMPETITION! VISIT TO SEE! | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  | removed feature? |
| `ME_TXT19_00014` | WHILE JUMPING, SWIPE INTO A WALL TO START A WALL RUN. | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT19_00015` | CONTINUE IN THE SAME DIMENSION BY REWINDING JUST BEFORE THE VORTEX SWALLOWS YOU! | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT19_00016` | EARN A SURPRISE REWARD BY COMPLETING THE FORTUNE HUNT. | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT19_00017` | INVITE YOUR FRIENDS AND THEN BEAT THEM ON THE LEADERBOARDS! | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  | removed feature? |
| `ME_TXT19_00018` | STAY ONLINE TO EXPLORE ALL THE GAME FEATURES. | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT19_00019` | DURING HAPPY HOURS YOU CAN REFILL SAND ROSES WITH ORBS! | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT19_00020` | THE TIME VORTEX CAN BEND TIME AND TELEPORT OBJECTS TO OTHER DIMENSIONS | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT19_00021` | WHEN IN DOUBT, JUMP FIRST, THEN STRAFE, AND YOU SHOULD BE SAFE! | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |
| `ME_TXT19_00022` | SAFETY LIES IN THE PATH OF THE ORBS. | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ |  |  |

### Daily bonus

| ID | English | es | fr | de | it | pt | ru | ja | ko | zh | Used | Note |
|---|---|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|---|
| `ME_TXT21_00003` | DAY VarName | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  |  |
| `ME_TXT21_00004` | DAILY BONUS | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | yes |  |
| `ME_TXT21_00005` | CURRENT STREAK | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | yes |  |
| `ME_TXT21_00006` | COLLECT BONUS FROM FRIENDS | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | yes | removed feature? |
| `ME_TXT21_00007` | NUDGE | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | yes | removed feature? |
| `ME_TXT21_00012` | SHARE | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | yes | removed feature? |
| `ME_TXT21_00008` | INVITE | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | removed feature? |
| `ME_TXT21_00009` | YOU | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | yes |  |
| `ME_TXT21_00010` | CONNECT TO FACEBOOK AND COLLECT REWARDS FROM ALL YOUR FRIENDS EVERYDAY! | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | yes | removed feature? |
| `ME_TXT21_00011` | CONNECT AND CLAIM | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  |  |

### Missions and quest results

| ID | English | es | fr | de | it | pt | ru | ja | ko | zh | Used | Note |
|---|---|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|---|
| `ME_TXT22_00082` | QUEST COMPLETED | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TXT22_00076` | QUEST VarName COMPLETE | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TXT22_00077` | QUEST VarName FAILED | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TXT22_00078` | QUEST VarName | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TXT22_00079` | CLAIM YOUR REWARDS | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TXT22_00080` | FORTUNE CARD | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TXT22_00081` | CLAIM | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |

### ME_TXT24

| ID | English | es | fr | de | it | pt | ru | ja | ko | zh | Used | Note |
|---|---|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|---|
| `ME_TXT24_00002` | USE VarName FORWARDS. |  | = |  |  |  |  | = | = |  | yes |  |

### Weapons

| ID | English | es | fr | de | it | pt | ru | ja | ko | zh | Used | Note |
|---|---|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|---|
| `ME_TX10_00029` | SELECTED WEAPON | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TX10_00030` | SELECT WEAPON | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TX10_00031` | BUY WEAPON | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TX10_00032` | CURRENT WEAPON | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  | ✗ | ✗ | yes |  |
| `ME_TX10_00034` | STAFF OF FORTUNE | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | yes |  |
| `ME_TX10_00035` | STAFF OF BOUNTY | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | yes |  |
| `ME_TX10_00033` | SPEAR OF ETERNAL BOUNTY | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |  |  |

## English written into the scripts

These phrases stand in the game's scripts themselves, not in the language files. This is a search of the scripts, not of what appears on screen:
some are placeholders that a translated line replaces, and some belong to screens the port never shows.

* +2 ENERGY
* 2/45 COMPLETED
* 200 GEMS + 50 ENERGY
* 200 GEMS + THE WARRIOR + 50 ENERGY
* A NEW UPDATE AVAILABLE.   PLEASE UPDATE THE GAME TO CONTINUE PLAYING
* ACCEPT
* ALERT
* ALERT!
* ALL
* ALL YOUR PURCHASES HAVE BEEN RESTORED
* ASK FRIENDS
* ATTACK
* BACK
* BEST VALUE!
* BONE DUNGEON
* BREAK ENEMY SHIELDS
* BUY GEMS
* BUY ORBS
* CARPET RIDE
* CARPET RIDE UNLOCKED
* CASPIAN FORESTS
* CASPIAN FORESTS UNLOCKED
* CHALLENGES
* CHARACTERS GALORE!
* CLAIM
* CLAIM YOUR CHARACTER
* COLLECT
* COLLECT TIME RUSH
* COME BACK BY TOMORROW FOR NEW DAILY CHALLENGE
* COMPLETE THE DAY 3 CHALLENGE
* COMPLETE THE DAY 5 CHALLENGE
* CONNECTING
* CONNECTING FACEBOOK
* CONNECTING FRIENDS
* CONNECTING LEADERBOARD
* CONTINUE THE RUN
* CONTINUE THE RUN FOR
* CURSED MASK
* Crazy!
* Crystals
* DAILY BONUS
* DAILY CHALLENGE
* DAILY CHALLENGE COMPLETED!
* DAILY CHALLENGE UNLOCKED
* DAY
* DEEP INTO THE VOID...
* DIE BY FALLING INTO
* DIMENSION UNLOCKED
* DISTANCE
* DISTANCE RUN:
* DISTANCE TO BEAT
* DO NOT BREAK
* DONE
* DOUBLE UP
* ENDLESS MODE
* ENDLESS RUN
* ENGLISH
* ETERNAL FALL
* ETERNAL WEALTH
* Epic!
* FACEBOOK LEADERBOARD
* FETCHING MESSAGES
* FINAL BLOOM
* FIND ALL THE
* FIRST BLOOM
* FLY OVER GAPS FOR
* FOLLOW US
* FORTUNE CARD
* FORTUNE CARD COLLECTED
* FORTUNE HUNT
* FORTUNE HUNT UNLOCKED
* FORTUNE LOST
* FREE
* FRIENDS YOU BEAT
* FULL REFILL
* GAME CENTER
* GAME CIRCLE
* GAME SERVICES
* GEAR OF DIVINITY
* GEARS OF DIVINITY
* GET
* GET A ORB GLORY CARD
* GET ALL 3 CHARACTERS!
* GET IN RICH STYLE!
* GET STARTED IN STYLE!
* Good!
* Great!
* HAVE
* HAVE WHAT IT TAKE
* HEADSTART
* HEADSTART UNLOCKED
* HUNT COMPLETED
* IN THE
* IN-APP PURCHASE IS RESTRICTED ON THIS DEVICE!
* INVITE
* IT SEEMED ALIVE, SWIRLING ITSELF AROUND THE PRINCE
* JUMP ATTACK
* Just Appear
* KEYS OF TIME
* LANGUAGE
* LATER
* LAVA CAVES UNLOCKED
* LIKE US
* LIMITED TIME OFFER!
* LOCATE THE ARTEFACTS IN THE ENDLESS  MODE
* LOGIN
* LOGIN TO FACEBOOK   COMPETE WITH FRIENDS!
* LOST EYE
* LUT DESERT
* MAGNET UNLOCKED
* MARKET STREETS
* MISSION COMPLETED
* MISSION PROGRESS
* MISSIONS COMPLETED!
* MONTH IS NOT CONSIDERED
* MORE FREE ATTEMPTS IN
* MORE TO BEAT YOUR
* MORE TO BEAT YOUR OWN HIGH SCORE!
* MULTIPLIER INCREASED
* MYSTERIOUS REWARDS
* NEW CHALLENGES
* NEW DIMENSION
* NEW HIGH SCORE
* NEW HIGH SCORE!
* NEW SCORE
* NEW VORTEX GAMEPLAY UNLOCKED
* NEW YORK SUBWAY UNLOCKED
* NEXT HUNT STARTS IN
* NEXT MILESTONE
* NO INTERNET!
* NO MESSAGES
* Next Charge:
* Nice!
* Not Enough Crystals
* Not Enough Premium
* OFFER EXPIRES :
* OFFER EXPIRES ON
* ORB GLORY
* ORB MAGNET
* ORB MINOR
* ORBS
* ORBS COLLECTED:
* OUT OF ENERGY
* PALACE OF AASMAN UNLOCKED
* PALACE OF ASMAAN
* PERFECT STREAK
* PERFECT STREAK!
* PETALS OF LOVE
* PHASE WHILE STRAFING
* PLAY DAILY FOR
* PLEASE MAKE SURE YOU ARE CONNECTED TO THE INTERNET
* POPULAR!
* POWER SAVING
* PULLING HIM IN
* PVP
* Personal Best
* QUEST
* QUEST FAILED
* RESULTS
* RETRY
* REWIND COOLDOWN UPGRADE UNLOCKED
* REWIND REFILL
* RUN
* RUN ON
* RUSH UNLOCKED
* Refill Sand
* Reset
* SALE ENDS -
* SALE ON GEMS
* SALE ON ORBS
* SAND ROSE POOL UNLOCKED
* SCORE
* SCORE DOUBLER
* SCORE DOUBLER UNLOCKED
* SCORE MULTIPLER
* SCORE MULTIPLIER
* SCORE MULTIPLIER:
* SECONDS LEFT FOR REWIND!
* SELECT
* SELECTED WEAPON
* SHARE
* SHIELD
* SHOP
* SLIDE ATTACK
* SLIDE UNDER
* SPIRIT LEAVES
* SUPPORT
* SUPPORT US!
* Sands of Time Instant Refill
* Sent A Gift
* Small Chump
* TAP
* TAP TAP TAP TO FLY!
* TAP TO CANCEL
* TAP TO OPEN
* TAP TO SKIP
* TARGET: 0m
* TERMS OF SERVICE
* THANK YOU FOR PLAYING! WE ARE CONSTANTLY WORKING ON IMPROVING THE GAME, AND WOULD LIKE TO HEAR FROM YOU.
* THANKS FOR UPDATING!
* THE CARD OF CHAOS.
* THE CHAR10
* THE CHAR8
* THE CHAR9
* THE CLERIC
* THE CLERIC UNLOCKED
* THE MAGUS
* THE MAGUS CAN FLOAT OVER GAPS!
* THE MAGUS UNLOCKED
* THE PRINCE
* THE PRINCESS
* THE PRINCESS UNLOCKED
* THE ROGUE
* THE ROGUE DOUBLES YOUR ORB EARNINGS!
* THE ROGUE UNLOCKED
* THE SAVIOR
* THE SAVIOR UNLOCKED
* THE STORM SEEMED TO BE GETTING FIERCER WITH EVERY STEP
* THE STORY
* TIME RUSH
* TO THE VERY SOURCE
* TOGGLE POWER SAVING ON/OFF
* TOKEN OF FAITH
* TOKEN OF LOVE
* TOTEMS OF CHAOS
* TRY AGAIN
* TWITTER
* Tap to Play
* UNLOCK
* UPDATE
* UPGRADE
* UPGRADE ORB MAGNET TO LEVEL
* UPGRADE REWIND COOLDOWN TO LEVEL
* UPGRADE RUSH TO LEVEL
* UPGRADE SCORE DOUBLER TO LEVEL
* UPGRADE SHIELD TO LEVEL
* UPGRADE YOUR MAGNET FOR BEST RESULTS!
* UPGRADE YOUR RUSH
* UPGRADE YOUR TIME POWERS
* Upgrade
* Use text HorizontalAlignment and VerticalAlignment for text blocks.
* WAITING
* WARNING:
* WATCH INTRO CINEMATIC
* WATCH VIDEO
* WEEKLY HUNT
* WELCOME TO PRINCE OF PERSIA DIMENSIONS
* WELCOME TO THE CARPET RIDE. TAP TO FLY THE CARPET
* WELCOME TO THE SHOP! UPGRADE YOUR POWERS AND BOOSTERS FROM HERE.
* WHERE THE TURMOILS OF TIME HAD BEEN LOCKED AWAY FOREVER
* WON
* WORLDWIDE
* WORLDWIDE LEADERBOARD
* Weekly Challenge Completed
* Well Done!
* YEAR IS NOT CONSIDERED
* YOU
* YOU HAVE UNLOCKED A NEW CHARACTER
* YOU NEED ENERGY TO CONTINUE
* YOU NEED MORE FOREST TOKENS!   FIND THEM IN FORTUNE CARDS!
* YOU NEED MORE IMMORTAL TOKENS!   FIND THEM IN FORTUNE CARDS!
* YOU NEED MORE LOST TOKENS!   FIND THEM IN FORTUNE CARDS!
* YOUR ONLINE DATA IS MORE RECENT! SYNC TO LATEST?
* earn bonus crystals
* jumps
* none
* wall-runs

Added by the port: "RELOOPED CONFIG" and "QUIT" (side menu), and the names "THE LOST SOUL", "THE FOREST SPIRIT", "THE WARRIOR", "THE IMMORTAL" in mission texts.

Text drawn into pictures was not checked.
