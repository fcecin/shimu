# Shimu Blog

Federated personal blog application packaged as a single-file `shimu-ces-app/v1` bundle (`blog.shimu`).

It runs as a sovereign CES Compute Service under `/h/<your-pubkey>/blog` and turns `shimu -x blog` into a full local-first editorial studio and federated reader anchored on real `cesweb` HTTPS URLs (`https://<server>/@<handle>/blog/<slug>`).

## Highlights

- **Federated Address Bar:** Every screen shows your canonical `https://<server>/@<handle>/blog/...` URL with clickable breadcrumbs, server switcher, editable address bar (`/`), browser Back/Forward/Refresh history, and 1-click Copy URL / `Web ↗` open.
- **Thermodynamic Front Page (`blogdir/v2`):** Readers burn irreversible CES fuel into the ownerless server directory to heat stories up. Every story tracks three transparent metrics (current temperature with a 24-hour half-life, total fuel burned per day of story age, and all-time fuel burned), sorted honestly by `Hot`, `New`, `Cold`, `Burn/day`, or `All-time`.
- **Pay-Per-Read, Auto-Unlock & Direct Tips:** Authors can set an optional per-story fuel price (`>= 1M` raw) and insert a `<!-- more -->` preview cutoff. Anonymous Web visitors see the free preview and paywall card; Shimu readers default to asking before every unlock (`auto_pay_max = 0`, configurable in Settings), routing up to ~90% via an `own:outbox` payout queue to the author's wallet and ~10% into storage rent (at the `1M` raw floor, fixed minimums make the split `60%` author / `30%` rent / `10%` tx margin). Readers can also tip any author directly.
- **Four Places:**
  - **Home:** Browse stories across the active CES server directory (`blogdir/v2`) with inline fuel Burn controls, your chronological cross-server **Following** feed, and a local **Saved** reading list (with pagination across all tabs), plus 1-click visit for any `@user@server` or `https://...` blog URL.
  - **Stories:** Manage Published stories (with live CES storage TTL bars, comment counts, Pinned / Unlisted / Page badges, O(1) earnings & 24h heat gauges, and `.md` export), auto-saved local Drafts (including unpublished edits to published stories), Markdown `.md` import with YAML frontmatter, and persistent Media assets (with top-aligned crops, full-size lightbox, pagination, and CES file deletion).
  - **Read:** Unified reader for your own blog and any remote/federated blog with static pages navigation (`/about`, `/now`, etc.), hero cover images, automatic collapsible Table of Contents (`>= 3` headings) with `#` section links, footnotes (`[^1]`), visible image captions, fenced code copy buttons, paginated stories & responses, clickable commenter identities, inline self-funded responses, thermal colophon (`Burn`, `Tip`, and `Keep alive`), `Save` bookmarking, `.md` export, full-size image lightbox, and in-app link interception.
  - **Write:** Distraction-free warm paper (light & dark themes synced with the outer exponential CES fuel gauge), WYSIWYG inline image blocks with drag-and-drop reordering and block Undo/Redo (`⌘Z` / `⌘⇧Z`), `.md` drag-drop import/export, `Break` preview cutoff marker, Markdown preview, paste/drop content-hashed image uploads, Smart Link Picker, `⌘S` local draft save, and a calm Pre-Publish Review Sheet (`⌘Enter`) with cover image picker, Pin / Unlisted / Static Page controls, storage horizon, and pay-per-read pricing.
- **Public Web, Feeds & Graph:** Every public blog page serves OpenGraph & Twitter cards (with hero/first-image `og:image`), canonical links, escaped JSON-LD (`Blog` / `BlogPosting`), `/feed.xml` (Atom), `/feed.json` (JSON Feed 1.1), `/sitemap.xml`, `/robots.txt`, raw Markdown at `/raw/<slug>`, automatic `301` redirects on slug rename, `[[wikilinks]]` with "Linked from" backlinks, signed cross-blog mentions ("Mentioned across CES"), zero-cron scheduled publishing (`publish_at`), O(1) cookieless read gauges flushed on `on_sleep()`, an accent-matched SVG monogram `/favicon.svg`, static pages in the top navigation bar, `?page=N` pagination, footnotes, and collapsible auto-TOC with zero client-side JavaScript.
- **Full Blog Backup & 1-Click Restore:** Export all stories (including paid bodies), blog metadata, and 301 redirects to one portable `.json` file from Settings, and restore onto any CES server in one click.
- **Unified 30-Day Renewal Lease:** CES hosting is rent-funded rather than archival — one-click `Renew 30d` extends your blog service, stories, and uploaded `blog-assets/*` media files together for another 30-day window (keep local `.json` backups for long-term archival).
- **Sandboxed Execution:** Client runs jailed under `--allow "core"` over the Shimu CES capability IPC broker with a bounded `spend:5G` budget and scoped `publish:blog-assets/`; browser UI runs in an opaque-origin sandboxed iframe with zero `.innerHTML` and strict CSP.

## Build from Source

The editable sources live under `apps/blog/src/` (`app.json`, `server.lua`, `blogdir.lua`, `client.shimu`, and `web/`). Pack the single-file bundle in pure Shimu:

```sh
shimu -x ces app pack ./apps/blog/src -o ./apps/blog/blog.shimu
```

## Inspect Before Installing

Inspect the embedded manifest and declared capabilities with zero code evaluation:

```sh
shimu -x ces app inspect ./apps/blog/blog.shimu
```

## Install

From a local clone of this repository:

```sh
shimu -x ces app install ./apps/blog/blog.shimu
```

Over HTTPS (optionally pinned with `--sha256 <hex64>`):

```sh
shimu -x ces app install https://raw.githubusercontent.com/fcecin/shimu/main/apps/blog/blog.shimu
```

This verifies the manifest, stores the bundle under `~/.shimu/ces/installed-apps/blog.shimu`, and installs the `shimu -x blog` command.

## Usage

Launch the detached local Studio & Reader in your browser (returns your terminal immediately):

```sh
shimu -x blog
shimu -x blog write
shimu -x blog stories
shimu -x blog @alice
shimu -x blog https://ces.pubcom.org/@alice/blog/hello
```

Manage background instances with `shimu -x ps`, `shimu -x logs <id>`, and `shimu -x stop <id>` (pass `--fg` to stay in the foreground or `--no-open` to print the URL without opening a browser).

CLI commands:

```sh
# Deploy or upgrade the personal blog service and configure metadata
shimu -x blog init --title "My Notes" --author "Alice" --handle alice

# Publish a Markdown file (or pipe from stdin with `-`)
shimu -x blog post ./hello.md --tags notes,ces --open
cat ./note.md | shimu -x blog post - --title "Quick Note" --tags notes

# List, read, or remove posts
shimu -x blog ls
shimu -x blog ls @alice/blog
shimu -x blog read hello
shimu -x blog read @alice/blog hello
shimu -x blog rm hello

# Post a self-funded reader comment or extend a comment's TTL
shimu -x blog comment @alice/blog hello "Great write-up." --name Bob
shimu -x blog keep @alice/blog hello 1 --tip 1000000

# Renew owner KV cells, export full JSON backup, open public URL, or check health
shimu -x blog upkeep --days 30
shimu -x blog export > blog-backup.json
shimu -x blog open
shimu -x blog open @alice/blog --no-open
shimu -x blog health
```

Pass `--ep host:port` to any subcommand to target a specific healthy CES server.

## When Not to Use Shimu Blog

- **ActivityPub / Fediverse timelines or email newsletter delivery:** Shimu Blog federates via Atom, JSON Feed 1.1, signed CES mentions, and `blogdir/v2` rather than ActivityPub or SMTP mailing lists (use WriteFreely or Ghost if you need Mastodon follow/boost or email newsletters).
- **Zero-upkeep permanent static archives:** CES hosting is rent-funded; if you forget to renew and stop running the CES daemon, content expires when rent runs out (use Hugo/Zola + GitHub Pages/Cloudflare for permanent static archival, and keep `shimu -x blog export > blog-backup.json` backups locally).
