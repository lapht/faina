// SPDX-License-Identifier: GPL-3.0-or-later
import starlight from "@astrojs/starlight";
import { defineConfig } from "astro/config";
import starlightLinksValidator from "starlight-links-validator";

// Published at https://lapht.github.io/faina/ by .github/workflows/site.yml.
export default defineConfig({
  site: "https://lapht.github.io",
  base: "/faina",
  trailingSlash: "always",
  telemetry: false,
  integrations: [
    starlight({
      title: "Faina",
      description: "A pocket lab for learning network security on a Nintendo Switch running Atmosphère.",
      favicon: "/brand/logo/favicon-32.png",
      head: [
        { tag: "link", attrs: { rel: "icon", href: "/faina/brand/logo/favicon-16.svg", type: "image/svg+xml" } },
        { tag: "meta", attrs: { property: "og:image", content: "https://lapht.github.io/faina/brand/social/social-preview.png" } },
      ],
      defaultLocale: "root",
      locales: {
        root: { label: "English", lang: "en" },
        it: { label: "Italiano", lang: "it" },
      },
      social: [{ icon: "github", label: "GitHub", href: "https://github.com/lapht/faina" }],
      editLink: { baseUrl: "https://github.com/lapht/faina/edit/main/site/" },
      customCss: ["./src/styles/faina.css"],
      components: {
        ThemeProvider: "./src/components/ThemeProvider.astro",
        ThemeSelect: "./src/components/ThemeSelect.astro",
        SiteTitle: "./src/components/SiteTitle.astro",
      },
      sidebar: [
        { label: "Download", translations: { it: "Download" }, slug: "download" },
        { label: "Install", translations: { it: "Installazione" }, slug: "install" },
        {
          label: "Lessons",
          translations: { it: "Lezioni" },
          items: [
            { label: "All lessons", translations: { it: "Tutte le lezioni" }, slug: "lessons" },
            { autogenerate: { directory: "lessons" } },
          ],
        },
        { label: "Contribute", translations: { it: "Contribuire" }, slug: "contribute" },
        { label: "FAQ", translations: { it: "Domande frequenti" }, slug: "faq" },
        { label: "Roadmap ↗", translations: { it: "Roadmap ↗" }, link: "https://github.com/lapht/faina/issues/56" },
      ],
      plugins: [starlightLinksValidator({ errorOnLocalLinks: true })],
    }),
  ],
});
