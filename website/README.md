# Dewtype website

The product site for Dewtype, served at <https://pouryafa81.github.io/Dewtype/>.

GitHub Actions publishes `website/` to GitHub Pages on every push to `main` that touches this folder. Self-hosting on your own server is optional; see [DEPLOY.md](DEPLOY.md).

It is a plain static site: HTML, one CSS file and a small vanilla JS file. There is **no build step**, no framework, no external fonts, CDNs or trackers (the page makes no third-party requests). `app.js` only fetches same-origin `version.json` (a relative URL, so it works at the site root and under `/Dewtype/`) to fill version labels.

```
website/
├── index.html            the page (all content lives here)
├── 404.html              not-found page
├── version.json          current app version shown on the page
├── favicon.svg           droplet icon (also used as the logo)
├── favicon-32.png
├── apple-touch-icon.png
├── robots.txt, sitemap.xml
├── .nojekyll             skip Jekyll if the host ever uses branch-based Pages
├── assets/
│   ├── style.css         light + dark via prefers-color-scheme
│   ├── app.js            nav, scroll reveal, hero demo, FAQ, version label
│   ├── flag.js           adds the `js` class before first paint
│   ├── og.jpg            1200x630 social preview
│   └── img/              app screens (AVIF + WebP + JPEG) and bubble states (WebP)
├── deploy/               deploy script, templates and agent runbook
├── DEPLOY.md             how to host it on your own server
└── README.md
```

## Preview locally

Any static file server works. Asset paths are relative (`assets/...`, `version.json`), so the page works both at the site root (self-hosted) and under `/Dewtype/` (GitHub Pages):

```bash
cd website
python3 -m http.server 8080
# open http://127.0.0.1:8080/
```

## Version labels

The page ships with fallback text such as `v0.6.1`. When JavaScript is on, `assets/app.js` reads `version.json` (same origin, relative to the page) and updates every `[data-version]` element.

When you tag a new app release, update both:

1. `website/version.json` (`version` and `tag`)
2. The fallback strings in `website/index.html` (search for `data-version`)

Do not fetch GitHub or any other host from the page; that would break the no-external-requests rule and the Content-Security-Policy.

## Serve it

On the server, the repeatable path is the script and runbook in [deploy/](deploy/AGENT.md):

```bash
sudo website/deploy/deploy.sh --domain SITE_HOST --dry-run
sudo website/deploy/deploy.sh --domain SITE_HOST --apply
```

`--dry-run` is the default. See [deploy/AGENT.md](deploy/AGENT.md) for detection, safety rules, updates and a prompt you can paste to an agent. [DEPLOY.md](DEPLOY.md) has the same Caddy, nginx and Docker configuration as a manual reference.

A typical file sync, if the site is already installed, is:

```bash
rsync -av --delete --exclude README.md --exclude DEPLOY.md --exclude deploy/ website/ SERVER:/srv/dewtype-site/
```

`deploy/` is the install tooling, not part of the public site, so exclude it unless you want those files served.

## Editing

- Text and structure: `index.html`.
- Colors and layout: CSS variables at the top of `assets/style.css` (the accent is the droplet's aqua).
- Motion respects `prefers-reduced-motion`; the page works with JavaScript disabled (content is shown immediately, and version labels keep their fallback text).
- The public host (`https://pouryafa81.github.io/Dewtype/`) appears in `index.html` (canonical and Open Graph tags), `robots.txt` and `sitemap.xml`. Change those if the public address changes. A self-hosted copy can keep these tags pointing at the public site.
- After a CSS or JS change, bump the `?v=` query on those links in `index.html` and `404.html` so caches refresh.
- App screenshots in `assets/img/` should stay current with the UI. Prefer AVIF and WebP with a JPEG fallback, and keep the set small. Redact the status bar and any notifications. Write alt text. Do not include personal data.
- The page is GPL-3.0-or-later with the rest of the repository; keep the license and contributor links accurate.
