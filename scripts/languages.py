#!/usr/bin/env python3
"""Build the offline layout profiles. Ship physical word keys, never phrases.

Run on a machine with standard XKB data and gettext catalogs. WebKit is
reserved for independent evaluation. --check compares only the XKB maps.
"""
import ctypes as C
from collections import Counter
from gettext import GNUTranslations
import json
from pathlib import Path
import re
import sys

root = Path(__file__).resolve().parents[1]
output = root / "Languages.js"
# Common conversation words missing from desktop UI translations.
extra = {
    "us": """hello hi hey world how are you what am is my name help please can
    thank thanks good morning evening night nice meet home this that for the
    today tomorrow yesterday have want would like love need write writing in
    english hebrew russian some text example wrong language keyboard layout
    testing test message send everything working going doing here there now
    fine welcome back great day see later tell me about more again time will
    where when why friend friends people beautiful happy birthday very much
    everyone all new year to be or not we they an and with of it on so no yes
    okay wait could should quick brown fox jumps over lazy dog weather outside
    go git push pull main origin checkout status add run npm sudo make install
    code build echo python cargo docker log ls cd cat vim curl find grep file
    true false let const class function return import from public private print""",
    "il": """שלום עולם היי הלו הי מה נשמע שלומך שלומכם קורה הכל בסדר טוב
    טובה לכולם בוקר ערב לילה צהריים טובים יום יפה נעים תודה רבה לך לכם בבקשה
    בכיף בהצלחה שבת שמח חג מזל שנה להתראות חבר חברים אנשים יקרים אנחנו פה
    כאן בבית איך היום מחר אתמול עכשיו מאוחר יותר אחר כך שוב אפשר עזרה צריך
    צריכה רוצה אוהב אוהבת אותך מאוד אני אתה את הוא היא הם אתכם האם יכול יכולה
    לעזור לי יש אין לי שאלה כותב כותבת כותבים לכתוב בעברית עברית באנגלית
    אנגלית רוסית ברוסית המקלדת מקלדת שפה השפה טעות בטעות הודעה לשלוח
    בדיקה בדיקת בדיקות של המערכת מערכת זאת זו זה רק עובד עובדת עובדים מעולה
    מצוין נהדר באמת כבר כל כך הזמן עוד כמה איפה מתי למה לא כן אבל על עם
    גם אם של שלי שלך לנו היה יהיה אחד שני חדשה חדש שמי קוראים מהיר הולך
    ללכת הביתה רוצה לראות אפשר לעשות את זה לדבר נתראה מתגעגע אליך סבבה
    אחי בסדר גמור אין בעיה נעים להכיר תל אביב ירושלים ישראל מזג האוויר בחוץ""",
    "ru": """привет мир здравствуйте как дела у тебя вас что нового всё все
    хорошо отлично спасибо большое пожалуйста доброе утро добрый день вечер
    спокойной ночи хорошего дня до свидания пока друзья мой моя меня зовут
    это тест проверка клавиатуры клавиатура раскладка текста текст сообщение
    русский язык на русском английском хочу писать пишу работает работа
    люблю тебе очень рад видеть нужна помощь помогите мне можно где когда
    сейчас сегодня завтра здесь дома приветствую всем удачи ещё раз погода""",
}
patterns = {"us": "[a-z]+", "il": "[א-ת]+", "ru": "[а-яё]+"}
keys = [49, *range(24, 36), *range(38, 49), *range(52, 62)]


def mapping(layout):
    lib = C.CDLL("libxkbcommon.so.0")
    ptr, num = C.c_void_p, C.c_uint32

    def fn(name, result, *args):
        f = getattr(lib, "xkb_" + name)
        f.argtypes, f.restype = args, result
        return f

    ctx = fn("context_new", ptr, num)(0)
    names = (C.c_char_p * 5)(b"evdev", b"pc105", layout.encode(), b"", b"")
    km = fn("keymap_new_from_names", ptr, ptr, ptr, num)(ctx, names, 0)
    assert km
    state = fn("state_new", ptr, ptr)(km)
    char = fn("state_key_get_utf32", num, ptr, num)
    chars = "".join(chr(char(state, key)) for key in keys)
    for kind, obj in (("state", state), ("keymap", km), ("context", ctx)):
        fn(kind + "_unref", None, ptr)(obj)
    assert len(set(chars)) == len(keys) and "\0" not in chars
    return chars


def words(layout):
    locale = {"us": "he", "il": "he", "ru": "ru"}[layout]
    counts = Counter()
    for path in sorted(Path("/usr/share/locale", locale, "LC_MESSAGES").glob("*.mo")):
        if path.stem.startswith("WebKitGTK"):
            continue
        with path.open("rb") as f:
            catalog = GNUTranslations(f)._catalog
        for pair in catalog.items():
            text = pair[layout != "us"]
            if isinstance(text, str):
                counts.update(re.findall(patterns[layout], text.lower()))
    if len(counts) < 1000:
        raise SystemExit("Missing translation catalogs for " + locale)
    # Avoid abbreviations, fragments and long identifiers.
    return {w for w, n in counts.most_common(10000)
            if 3 <= len(w) <= 16 and (len(w) > 3 or n >= 3)} | set(extra[layout].split())


if __name__ == "__main__":
    maps = {lang: mapping(lang) for lang in extra}
    if sys.argv[1:] == ["--check"]:
        data = json.loads(output.read_text().split("const profiles = ", 1)[1])
        assert maps == {key: value["chars"] for key, value in data.items()}
        print("Verified standard US, Israeli and Russian XKB maps")
    else:
        profiles = {}
        for lang, chars in maps.items():
            table = str.maketrans(chars, maps["us"])
            vocab = sorted({w.translate(table) for w in words(lang) if len(w) >= 2})
            # One string per layout keeps the QML heap small. Each prefix
            # indexes a space-delimited range, including empty suffixes.
            buckets, ranges, suffixes = {}, {}, ""
            for word in vocab:
                buckets.setdefault(word[:2], []).append(word[2:])
            for key, endings in buckets.items():
                start = len(suffixes)
                suffixes += " " + " ".join(endings) + " "
                ranges[key] = [start, len(suffixes)]
            profiles[lang] = {"chars": chars, "ranges": ranges, "suffixes": suffixes}
            print(lang, chars, len(vocab))
        output.write_text("// Generated by scripts/languages.py from XKB and local word counts.\n"
                          "const profiles = " + json.dumps(profiles, ensure_ascii=False, indent=2) + "\n")
