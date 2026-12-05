# Deploy the Dewtype website (agent runbook)

This runbook is for an AI agent or a human operator on the server that will
optionally self-host the static site. The public site is already on GitHub
Pages at https://pouryafa81.github.io/Dewtype/. The site lives in `website/`
at the repository root. There is no build step.

The helper script is `website/deploy/deploy.sh`. It is idempotent. The default
mode is `--dry-run` (print a plan, change nothing). Pass `--apply` to act.

Placeholders used below:

- `SITE_HOST` — the public hostname (for example `app.example.com`)
- `REPO` — a clone of this repository on the server

Do not hard-code anyone's hostname, IP or username into a command you will
commit. Pass `SITE_HOST` as an argument.

## What never to do

- Do not change DNS unless the owner explicitly asked you to.
- Do not edit or overwrite existing site configs (other Caddy/nginx/Traefik
  hosts, other compose stacks, or a shared Caddyfile / nginx default). The
  script writes a *separate* snippet for this host only.
- Do not bind a second web server to ports 80 or 443 if something is already
  there.
- Do not restart unrelated containers or services. Reload only the proxy you
  added this host to, or recreate only the `dewtype-site` container.
- Do not force-reload or `systemctl restart` a proxy when a graceful
  `reload` will do.
- Do not delete other files under `/srv`, `/etc/caddy`, `/etc/nginx`, or
  `/var/lib` besides the paths the script recorded for this site.
- Do not run `--apply` until you have read the dry-run output and it matches
  the detected ingress.

## 1. Get the files onto the server

The repository may be private. Use whichever option already works on this
machine:

```bash
# Authenticated git or GitHub CLI (preferred)
gh repo clone PouryaFA81/Dewtype
# or: git clone git@github.com:PouryaFA81/Dewtype.git

cd Dewtype
git pull --ff-only
```

If `gh` or `git` cannot see the repository, ask the owner to authenticate, or
to copy the `website/` tree onto the server (for example with `rsync` or
`scp`). Then set `--source` to that `website/` folder.

Confirm you are looking at the static site:

```bash
test -f website/index.html && test -d website/assets && test -x website/deploy/deploy.sh
```

## 2. Check the machine first

Record the answers. Do not change anything yet.

```bash
# Who is already serving HTTPS?
sudo ss -ltnp | grep -E ':(80|443)\b' || true
docker ps --format '{{.Names}}\t{{.Image}}\t{{.Ports}}' || true

# Does the hostname resolve, and to this machine?
dig +short SITE_HOST
# Compare with this server's public address (if it has one) and with
# `hostname -I`. Do not change DNS yourself.

# Disk and permissions
id
sudo -n true && echo 'passwordless sudo' || echo 'sudo may prompt'
```

Decision points:

| What you found | What to do |
| --- | --- |
| Host Caddy on 80/443 | `--proxy auto` (or `--proxy caddy`). The script writes a separate snippet. If the main Caddyfile does not already `import` a directory, add only the one `import` line the script prints, after backing up the Caddyfile. |
| Host nginx on 80/443 | `--proxy auto` (or `--proxy nginx`). The script writes a new file under `sites-available` / `conf.d`. If no certificate exists yet, it writes HTTP only and prints a `certbot` command. |
| Traefik, Nginx Proxy Manager, or nginx-proxy in Docker | Dry-run with `--proxy auto`, then start the static container with `--proxy nginx-container --apply`. Point the existing proxy at `http://127.0.0.1:8081` (or fill in Traefik labels from *your* Traefik network, entrypoints and cert resolver — do not invent them). |
| Caddy or nginx *inside* a container, publishing 80/443 | Do not write host `/etc/caddy` or `/etc/nginx` unless that path is bind-mounted into the container. Follow the manual steps the script prints (inspect mounts, add a new snippet, reload *that* container only). |
| Nothing on 80/443 | Do not bind 80/443 automatically. Either install the same proxy the rest of the lab uses and re-run, or start `--proxy nginx-container` on loopback and put a proxy in front later. |
| Something unrecognized on 80/443 | Stop. Inspect it. Do not install another proxy beside it. |

## 3. Dry-run, then apply

From the repository root (or any directory, using an absolute path):

```bash
sudo website/deploy/deploy.sh --domain SITE_HOST --dry-run
```

Read the plan. It should name the detected ingress, the web root (default
`/srv/dewtype-site`), the config file it would write, and any manual step.

If the plan is correct:

```bash
sudo website/deploy/deploy.sh --domain SITE_HOST --apply
```

Useful options (all optional besides `--domain`):

```text
--root PATH            web root (default /srv/dewtype-site)
--proxy TYPE           caddy | nginx | nginx-container | auto (default auto)
--source PATH          website/ folder if it is not next to this script
--port PORT            loopback port for nginx-container (default 8081)
--compose-dir PATH     directory for docker-compose.yml (default <root>-compose)
--update               re-sync files only; leave proxy config alone
--uninstall            remove this site's files and the config this script wrote
```

The script exits `0` on success, `1` on error (and rolls back a config it
just wrote if validation or reload failed), and `2` when files are in place
but a manual proxy step is still required. Treat exit `2` as "continue with
the printed steps", not as a hard failure of the file sync.

## 4. Verify

The script already curls the hostname (and the loopback port, for
nginx-container). Repeat it yourself:

```bash
curl -sI https://SITE_HOST/ | head -n 5
curl -s -o /dev/null -w "%{http_code}\n" https://SITE_HOST/assets/style.css
curl -s -o /dev/null -w "%{http_code}\n" https://SITE_HOST/nope
```

Expect `200` for `/` and `/assets/style.css`, and `404` for `/nope` (the
custom 404 page). If HTTPS fails because DNS or the certificate is not ready,
an HTTP check or a loopback check (`http://127.0.0.1:8081/`) is enough to
confirm the files are being served.

Open the site on a phone and a desktop, in light and dark mode, and confirm
the droplet icon and the social preview (Open Graph image).

## 5. Update later

Pull a newer checkout (or copy a newer `website/` tree), then:

```bash
sudo website/deploy/deploy.sh --domain SITE_HOST --update --apply
```

That re-syncs files only. The previous web root is backed up under
`/var/backups/dewtype-site/`. Nothing else needs a restart; the files are
static.

To change proxy configuration (for example after a certificate has been
issued), run a full `--apply` again, not `--update`.

## 6. Uninstall

```bash
sudo website/deploy/deploy.sh --domain SITE_HOST --uninstall --dry-run
sudo website/deploy/deploy.sh --domain SITE_HOST --uninstall --apply
```

This removes the web root, the snippet or compose file *this* script wrote,
and reloads the host proxy if it is Caddy or nginx. Other hosts are left
alone. Backups under `/var/backups/dewtype-site/` are kept.

## Templates

| File | Use |
| --- | --- |
| `Caddyfile.snippet` | Separate Caddy site block |
| `nginx.conf` | nginx server blocks with TLS |
| `nginx-http.conf` | nginx server block before a certificate exists |
| `docker-compose.yml` | `nginx:alpine` on loopback, optional Traefik labels (commented) |
| `nginx-container.default.conf` | nginx config *inside* that container |

Placeholders in the templates are `__SITE_HOST__`, `__SITE_ROOT__` and
`__PUBLISH_PORT__`. The script substitutes them. If you copy a template by
hand, do the same.

## Prompt you can paste to an agent on the server

The official Dewtype site is on GitHub Pages. To optionally self-host a copy at dewtype.example.com, clone or pull the public repo PouryaFA81/Dewtype on this server and follow website/deploy/AGENT.md. Run `website/deploy/deploy.sh --domain dewtype.example.com --dry-run`, read the plan, then apply it with `--apply`. Do not change DNS, do not edit other site configs, and do not restart unrelated containers.
