// SPDX-License-Identifier: GPL-3.0-or-later
import { defineCollection, z } from "astro:content";
import { docsLoader } from "@astrojs/starlight/loaders";
import { docsSchema } from "@astrojs/starlight/schema";

export const collections = {
  docs: defineCollection({
    loader: docsLoader(),
    schema: docsSchema({
      extend: z.object({
        lessonId: z.string().optional(), // set on lessons generated from content/lessons
        usesCli: z.boolean().optional(),
      }),
    }),
  }),
};
