# Hosting the Dewtype website

The public site is served free from GitHub Pages at <https://pouryafa81.github.io/Dewtype/>. A workflow in `.github/workflows/pages.yml` publishes the `website/` folder (excluding this file, `README.md` and `deploy/`) when those files change on `main`.

This guide is for optional self-hosting on your own server. The site is static files, and anything that can serve a folder over HTTPS can host it. This guide uses placeholders: replace `SITE_HOST` (for example `dewtype.example.com`), `SERVER` (your server's address or SSH alias) and `/srv/dewtype-site` (the folder on the server).

## Automated deploy

A script and an agent runbook live in [deploy/AGENT.md](deploy/AGENT.md). On the server that will host the site, from the repository root:

```bash
sudo website/deploy/deploy.sh --domain SITE_HOST --dry-run
sudo website/deploy/deploy.sh --domain SITE_HOST --apply
```

`--dry-run` is the default and makes no changes. The script detects what already owns ports 80 and 443, writes a *separate* config snippet for `SITE_HOST` (it will not edit other sites), validates, reloads gracefully, and rolls back on failure. For Traefik, Nginx Proxy Manager, or anything it cannot change safely, it prints the exact manual steps instead of guessing.

Use `--update --apply` later to re-sync files only, and `--uninstall` to remove this site and the snippet the script wrote. The rest of this document is the manual equivalent of the same options.

## 1. Prepare DNS

Create a record for `SITE_HOST` that points to the same public address your other sites already use:

- an `A` / `AAAA` record to your public IP, or a `CNAME` to a host that already points there, **or**
- nothing, if you already have a wildcard record for the parent domain.

Check that it resolves before you continue:

```bash
dig +short SITE_HOST
```

Your router or firewall must already forward ports 80 and 443 to the machine that terminates HTTPS (the reverse proxy). If other sites on the same server work from outside, this is already done.

## 2. Find how your server already does HTTPS

Do not add a second web server on port 443. Use the one that exists. On the server, look at what is listening:

```bash
sudo ss -ltnp | grep -E ':(80|443)\b'
docker ps --format '{{.Names}}\t{{.Image}}\t{{.Ports}}'
```

- **Caddy** (native or container): follow *Option A*. Caddy gets and renews the certificate itself.
- **nginx** (native or container): follow *Option B*. Add a certificate the same way your other sites do.
- **Anything else** (Traefik, Nginx Proxy Manager, …): run the static container from *Option C* and add it as a new host there, the same way you added your other apps.

## 3. Copy the files

From the repository root on your computer:

```bash
rsync -av --delete website/ SERVER:/srv/dewtype-site/ --exclude README.md --exclude DEPLOY.md --exclude deploy/
```

(`scp -r` works too. `README.md`, `DEPLOY.md` and `deploy/` are for developers and do not need to be served.)

Make sure the web server can read the folder (`chmod -R a+rX /srv/dewtype-site`).

## 4. Configure the host

### Option A: Caddy

Add to your Caddyfile:

```caddyfile
SITE_HOST {
	root * /srv/dewtype-site
	encode zstd gzip
	file_server
	handle_errors {
		rewrite * /404.html
		file_server
	}
	header {
		Strict-Transport-Security "max-age=31536000"
		X-Content-Type-Options nosniff
		Referrer-Policy strict-origin-when-cross-origin
		Content-Security-Policy "default-src 'self'; img-src 'self' data:; base-uri 'none'; form-action 'none'; frame-ancestors 'none'"
	}
	@static path /assets/*
	header @static Cache-Control "public, max-age=604800"
}
```

If Caddy runs in a container, mount the folder read-only (`-v /srv/dewtype-site:/srv/dewtype-site:ro`) and reload: `caddy reload --config /etc/caddy/Caddyfile` (or restart the container).

### Option B: nginx

```nginx
server {
    listen 443 ssl;
    http2 on;
    server_name SITE_HOST;

    # same certificate setup you use for your other sites, for example Let's Encrypt:
    ssl_certificate     /etc/letsencrypt/live/SITE_HOST/fullchain.pem;
    ssl_certificate_key /etc/letsencrypt/live/SITE_HOST/privkey.pem;

    root /srv/dewtype-site;
    index index.html;
    error_page 404 /404.html;

    gzip on;
    gzip_types text/css application/javascript image/svg+xml text/xml;

    add_header Strict-Transport-Security "max-age=31536000" always;
    add_header X-Content-Type-Options nosniff always;
    add_header Referrer-Policy strict-origin-when-cross-origin always;
    add_header Content-Security-Policy "default-src 'self'; img-src 'self' data:; base-uri 'none'; form-action 'none'; frame-ancestors 'none'" always;

    location /assets/ { add_header Cache-Control "public, max-age=604800"; }
    location / { try_files $uri $uri/ =404; }
}

server {
    listen 80;
    server_name SITE_HOST;
    return 301 https://$host$request_uri;
}
```

Certificate (if you do not already have one): `sudo certbot certonly --webroot -w /var/www/html -d SITE_HOST` (or the DNS challenge your setup uses). Then `sudo nginx -t && sudo systemctl reload nginx`.

(When you add `add_header` inside `location /assets/`, nginx drops the server-level headers for that location. That is fine for static images and CSS.)

### Option C: a small container

Use this when your proxy routes to containers. Create `docker-compose.yml` next to the files:

```yaml
services:
  dewtype-site:
    image: nginx:alpine
    restart: unless-stopped
    volumes:
      - /srv/dewtype-site:/usr/share/nginx/html:ro
    # Join the same Docker network as your reverse proxy, or publish a local-only port:
    ports:
      - "127.0.0.1:8081:80"
```

Start it with `docker compose up -d`. Then add `SITE_HOST` to your reverse proxy with the upstream `http://127.0.0.1:8081` (or `http://dewtype-site:80` on a shared network). The proxy keeps handling HTTPS.

## 5. Verify

```bash
curl -sI https://SITE_HOST/ | head -n 5            # 200, valid certificate
curl -s -o /dev/null -w "%{http_code}\n" https://SITE_HOST/assets/style.css
curl -s -o /dev/null -w "%{http_code}\n" https://SITE_HOST/nope   # 404
```

Open the site on a phone and on a desktop, in light and dark mode. Check that the droplet icon shows in the tab and that sharing the link shows the social preview image.

## 6. Updating

Pull the repository, then repeat step 3. There is nothing to restart: the files are static. Bump nothing else; CSS and JS URLs have no hashes, so after a design change give browsers a week of cache or add `?v=2` to the links in `index.html`.

## Rollback

Keep the previous copy: `rsync -a /srv/dewtype-site/ /srv/dewtype-site.prev/` before each update, and swap back if needed.

## Platform download maintenance

The published Android APK is independent of the desktop previews. Update Android's version and tag in `version.json` and the matching static Android labels, filename and URLs in `index.html` together, so download works without JavaScript. Run `python3 website/deploy/check-android-release.py` from the repository root. Do not link a temporary CI artifact or the synthetic fixture archive as a public desktop download. When a desktop release is approved, use its tested artifacts and separate `desktop-v*` tag rather than triggering the Android `v*` release workflow.
