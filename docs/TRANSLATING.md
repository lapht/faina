# Translating Faina

You do not need to program or install anything: everything can be done on the GitHub
website. Partial translations are welcome. Anything you have not translated yet is
shown in English.

## What there is to translate

| Where | What |
|---|---|
| `resources/i18n/en-US/*.json` | the interface: messages, findings, errors, app screens (`app.json`), diagnostics (`diag.json`), challenges (`challenge.json`), the mascot's lines (`mascot.json`), borealis' own hints (`hints.json`) |
| `content/lessons/en-US/*.md` | lessons in Markdown |
| `content/quizzes/en-US/*.json` | one quiz per lesson |

Each language has its own folder next to `en-US`, named with the code the app
understands: `it`, `de`, `fr`, `es`, `pt-BR`, `ja`, `ko`, `zh-Hans`, `nl`, `pl`, `ru`... (the
full list is in `tools/check_i18n.py`).

## Add a language from the GitHub website

1. Open an issue with the **New language** template, so others know you are on it.
2. Go to `resources/i18n/en-US/`, open a file (for example `finding.json`) and copy its content.
3. Go back to `resources/i18n/`, click **Add file > Create new file** and type the path
   with your language code, for example `de/finding.json`. Paste and translate.
4. At the bottom choose **Create a new branch** and **Propose new file**, then open the
   pull request. GitHub will create a fork for you if needed.
5. CI checks your file. If something is wrong you will see a red mark with the reason;
   you can fix the file in the same pull request.

Lessons work the same way: copy `content/lessons/en-US/<id>.md` to
`content/lessons/<code>/<id>.md` **with the same file name**, and translate.

Quizzes too: copy `content/quizzes/en-US/<lesson>.json` to
`content/quizzes/<code>/<lesson>.json` and translate `question`, `choices` and
`explain`. Keep `id`, the **order** of the choices, `answer` (the number of the right
choice, counting from 0) and `source` exactly as in English: the checker compares them.
Never invent facts or statistics; every question names its source.

## Rules the checker enforces

- Files must be valid JSON. Keep the quotes, commas and braces exactly as in English.
- Translate only the **values** (the text after the colon), never the **keys**.
- Keep every placeholder in curly braces, spelled exactly as in English:
  `"Telnet is open on port {port}"` becomes `"Telnet ist auf Port {port} offen"`.
  You may move it, but not rename, remove or add one. `{{` and `}}` are literal braces.
- `\n` is a line break; keep it where a new line is needed.
- No new keys or files that do not exist in English.

Missing keys produce only a warning with your completion percentage.

## Tone: the mascot

Every finding has a `quip`: a short comment by the faina, a competent, sleepless and
cynical animal. **Adapt the joke, do not translate it literally.** Keep the meaning and
the dry tone, use an idiom that works in your language, keep it short. The English
"Telnet open. In 2026. Bold." became "Telnet aperto. Nel 2026. Coraggioso." in Italian,
but "Tick tock." would not survive a literal translation everywhere.

The mascot's sprites, its voice and sample lines in English and Italian are in the
brand guide, [brand/BRAND.md](../brand/BRAND.md) ("Mascot"): read them before writing
quips. One line, two at most; joke about the configuration, never about the person.
You may rewrite a joke instead of translating it. The sample line about a default
password is not used in the app: Faina never tests credentials. The tagline
"Sniff. Learn. Defend." stays in English in every language.

The joke never replaces the explanation: `title`, `explain` and `fix` must stay
precise, neutral and technically correct. If you are unsure about a technical term,
keep the English one.

## Check locally (optional)

```sh
python3 tools/check_i18n.py
```
