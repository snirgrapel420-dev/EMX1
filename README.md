<div dir="rtl">

# EMX Recon

סינת VST3 בהשראת מנוע הסינת של Korg EMX-1: ‏16 מודלי אוסילטור, פילטר עם Drive, ‏EG ואפנון, שלושה מעבדי אפקטים ושלב Valve.

**זה לא שחזור מדויק של החומרה.** המבנה והטווחים מבוססים על המדריך הרשמי. הצליל הפנימי והעקומות הם הערכה, ושום דבר לא נמדד מול מכשיר. הפירוט ב-docs/RESEARCH.md.

## בנייה במחשב
צריך CMake 3.22 ומעלה, Git, ו-Visual Studio 2022 (Windows) או Xcode (Mac). JUCE יורד אוטומטית.

```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release
```

את התיקייה `EMX Recon.vst3` מתוך `build/EmxRecon_artefacts/Release/VST3` מעתיקים אל:
- Windows: `C:\Program Files\Common Files\VST3`
- Mac: `~/Library/Audio/Plug-Ins/VST3`

## בלי להתקין כלום
מעלים את התיקייה ל-repository ב-GitHub. הקובץ `.github/workflows/build.yml` בונה ל-Windows ול-Mac, ואת הפלאגין מורידים מלשונית Actions.

## סיקוונסר, פריסטים ו-Glide
- **פריסטים:** בסרגל העליון (לידים, באסים, פלאקים, ארפ, פדים, טקסטורות).
- **SEQUENCER + TRANCE:** בוחרים תפקיד ואורך, לוחצים GENERATE ומדליקים SEQUENCER.
  - While key held: מנגן כשמוחזק קליד. C4 מנגן כמו שכתוב, וקליד אחר מבצע טרנספוזיציה.
  - Follow DAW: מסונכרן ל-Play של ה-DAW.
  - LOCK TO SCALE: מיישר קלידים וטרנספוזיציה לסולם שנבחר.
- בעריכה: קליק מוסיף או מוחק תו, קליק ימני הוא slide.
- לכל מופע פלאגין יש פטרן אחד. לבאס וליד יחד פותחים שני מופעים.
- **GLIDE** פועל בין תווים קשורים כש-VOICES הוא 1.

## שימוש
- קליק ימני על פקד: MIDI Learn.
- Load PCM WAV (במודלים 14 ו-15): טוען דגימה משלך לחריץ שנבחר. דגימות Korg לא כלולות.
- מודל 16 צריך קלט אודיו שמנותב לפלאגין, וגם תו MIDI שמוחזק.

JUCE מופץ ברישיון משלו (AGPLv3 או מסחרי). כדאי לבדוק אותו לפני הפצה.

</div>
