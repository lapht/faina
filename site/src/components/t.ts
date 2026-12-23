// SPDX-License-Identifier: GPL-3.0-or-later
// Strings used by the site's own components. Pages carry their own text.
// A language without an entry here falls back to English.
const strings = {
  en: {
    "release.none": "No release could be read when this page was built.",
    "release.see_all": "See all releases on GitHub",
    "release.pre": "Pre-release: for testing. There is no stable release yet.",
    "release.pre_with_stable": "Pre-release: for testing. The newest stable release is listed on GitHub.",
    "release.stable": "Stable release.",
    "release.preview": "Pre-release for testing, its fixes tested on PC only:",
    "release.latest": "Latest release",
    "release.published": "Published",
    "release.file": "File",
    "release.size": "Size",
    "release.sha": "SHA-256",
    "release.notes": "Release notes",
    "req.tested": "Tested on a console",
    "req.none": "Nothing is tested on a console yet. The first test is planned on:",
    "req.should": "Should work",
    "req.should_text": "Any console where Atmosphère runs and hbmenu opens. This is what the code is built for, not something we have checked.",
    "req.console": "Console",
    "req.firmware": "Firmware",
    "req.atmosphere": "Atmosphère",
    "req.faina": "Faina",
    "req.result.partial_no_scan": "Partial: everything worked except the network scan, which never started (fixed in alpha.3)",
    "req.result.passed_known_limits": "Passed, including a full scan of a home network; the same app as v0.1.0. Known limits, fixed in 0.1.1: sleep during a scan was not detected, some device kinds were wrong",
    "req.next": "Next test:",
    "comp.language": "Language",
    "comp.strings": "App strings",
    "comp.lessons": "Lessons",
    "comp.quizzes": "Quizzes",
    "comp.reference": "reference",
    "shots.caption": "Screenshots of the PC version with test data. There are no screenshots from a console yet.",
  },
  it: {
    "release.none": "Quando questa pagina è stata generata non è stato possibile leggere le release.",
    "release.see_all": "Tutte le release su GitHub",
    "release.pre": "Pre-release: serve per le prove. Non esiste ancora una release stabile.",
    "release.pre_with_stable": "Pre-release: serve per le prove. L'ultima release stabile è elencata su GitHub.",
    "release.preview": "Pre-release per le prove, correzioni provate solo su PC:",
    "release.stable": "Release stabile.",
    "release.latest": "Ultima release",
    "release.published": "Pubblicata il",
    "release.file": "File",
    "release.size": "Dimensione",
    "release.sha": "SHA-256",
    "release.notes": "Note di rilascio",
    "req.tested": "Provata su console",
    "req.none": "Nessuna versione è ancora provata su console. La prima prova è prevista su:",
    "req.should": "Dovrebbe funzionare",
    "req.should_text": "Qualsiasi console su cui gira Atmosphère e si apre hbmenu. È ciò per cui il codice è compilato, non qualcosa che abbiamo verificato.",
    "req.console": "Console",
    "req.firmware": "Firmware",
    "req.atmosphere": "Atmosphère",
    "req.faina": "Faina",
    "req.result.partial_no_scan": "Parziale: ha funzionato tutto tranne la scansione della rete, che non è mai partita (corretto nella alpha.3)",
    "req.result.passed_known_limits": "Superata, compresa una scansione completa di una rete di casa; è la stessa app della v0.1.0. Limiti noti, corretti nella 0.1.1: lo standby durante una scansione non veniva rilevato, alcuni tipi di dispositivo erano sbagliati",
    "req.next": "Prossima prova:",
    "comp.language": "Lingua",
    "comp.strings": "Testi dell'app",
    "comp.lessons": "Lezioni",
    "comp.quizzes": "Quiz",
    "comp.reference": "riferimento",
    "shots.caption": "Schermate della versione per PC con dati di prova. Non ci sono ancora schermate dalla console.",
  },
} as const;

type Key = keyof (typeof strings)["en"];

export function t(locale: string | undefined, key: Key): string {
  const lang = (locale ?? "en") as keyof typeof strings;
  return (strings[lang] as Record<string, string> | undefined)?.[key] ?? strings.en[key];
}
