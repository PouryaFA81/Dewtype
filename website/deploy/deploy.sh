#!/usr/bin/env bash
# Install, update, or uninstall the Dewtype static website on this server.
# Default mode is --dry-run. Pass --apply to make changes.
set -euo pipefail

usage() {
  cat <<'EOF'
Usage: deploy.sh --domain NAME [options]

Install, update, or uninstall the Dewtype static website on this server.

Options:
  --domain NAME          Site hostname (required). Example: app.example.com
  --root PATH            Web root (default: /srv/dewtype-site)
  --proxy TYPE           caddy | nginx | nginx-container | auto (default: auto)
  --source PATH          Path to the website/ folder (default: parent of this script)
  --port PORT            Loopback port for nginx-container (default: 8081)
  --compose-dir PATH     Directory for docker-compose.yml (default: <root>-compose)
  --dry-run              Print the plan and make no changes (default)
  --apply                Make changes
  --update               Only re-sync site files (no proxy config changes)
  --uninstall            Remove this site's files and the config this script wrote
  -h, --help             Show this help

The script is idempotent. It writes a separate config file for the domain
and never edits other site configs. Anything it overwrites is backed up
first. Config is validated before a graceful reload; a failed validation
or reload is rolled back.

For Traefik, Nginx Proxy Manager, or any setup it cannot change safely,
the script syncs files if asked, then prints exact manual steps and exits
without touching the proxy.
EOF
}

# ---------------------------------------------------------------------------
# Defaults and argument parsing
# ---------------------------------------------------------------------------

MODE="dry-run"
ACTION="install"
DOMAIN=""
SITE_ROOT="/srv/dewtype-site"
PROXY="auto"
SITE_SRC=""
PUBLISH_PORT="8081"
COMPOSE_DIR=""
STATE_DIR="${DEWTYPE_STATE_DIR:-/var/lib/dewtype-site}"
BACKUP_BASE="${DEWTYPE_BACKUP_BASE:-/var/backups/dewtype-site}"
MANUAL_REQUIRED=0
DETECTED_INGRESS=""
DETECTED_DETAIL=""
CHOSEN_PROXY=""
CONFIG_PATH=""
CONFIG_LINK=""
CERT_STATUS="unknown"
PUBLIC_IP=""
DNS_IPS=""
DNS_NOTE=""
VERIFY_LINES=()

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
DEFAULT_SRC="$(cd "${SCRIPT_DIR}/.." && pwd)"

# nginx, caddy and other services often live in sbin, which may be missing
# from an unprivileged user PATH. maybe_sudo alone does not help have_cmd.
for _sbin in /usr/sbin /usr/local/sbin /sbin; do
  case ":${PATH}:" in
    *":${_sbin}:"*) ;;
    *) PATH="${PATH}:${_sbin}" ;;
  esac
done
export PATH

die() { printf 'error: %s\n' "$*" >&2; exit 1; }
log() { printf '%s\n' "$*"; }
info() { printf '==> %s\n' "$*"; }
ok() { printf 'ok: %s\n' "$*"; }
warn() { printf 'warn: %s\n' "$*"; }

need_value() {
  local flag="$1" value="${2-}"
  [[ -n "${value}" && "${value}" != --* ]] || die "${flag} requires a value"
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    --domain)
      need_value "$1" "${2-}"
      DOMAIN="$2"
      shift 2
      ;;
    --root)
      need_value "$1" "${2-}"
      SITE_ROOT="$2"
      shift 2
      ;;
    --proxy)
      need_value "$1" "${2-}"
      PROXY="$2"
      shift 2
      ;;
    --source)
      need_value "$1" "${2-}"
      SITE_SRC="$2"
      shift 2
      ;;
    --port)
      need_value "$1" "${2-}"
      PUBLISH_PORT="$2"
      shift 2
      ;;
    --compose-dir)
      need_value "$1" "${2-}"
      COMPOSE_DIR="$2"
      shift 2
      ;;
    --dry-run)
      MODE="dry-run"
      shift
      ;;
    --apply)
      MODE="apply"
      shift
      ;;
    --update)
      ACTION="update"
      shift
      ;;
    --uninstall)
      ACTION="uninstall"
      shift
      ;;
    -h|--help)
      usage
      exit 0
      ;;
    *)
      die "unknown argument: $1"
      ;;
  esac
done

is_dry() { [[ "${MODE}" == "dry-run" ]]; }

# ---------------------------------------------------------------------------
# Validation of inputs
# ---------------------------------------------------------------------------

[[ -n "${DOMAIN}" ]] || { usage >&2; die "--domain is required (no default)"; }

[[ "${DOMAIN}" =~ ^[A-Za-z0-9]([A-Za-z0-9-]*[A-Za-z0-9])?(\.[A-Za-z0-9]([A-Za-z0-9-]*[A-Za-z0-9])?)+$ ]] \
  || die "domain '${DOMAIN}' does not look like a hostname (example: app.example.com)"

case "${PROXY}" in
  caddy|nginx|nginx-container|auto) ;;
  *) die "--proxy must be caddy, nginx, nginx-container, or auto" ;;
esac

if [[ ! "${PUBLISH_PORT}" =~ ^[0-9]+$ ]] || (( PUBLISH_PORT < 1 || PUBLISH_PORT > 65535 )); then
  die "--port must be an integer from 1 to 65535"
fi

if [[ -z "${SITE_SRC}" ]]; then
  SITE_SRC="${DEFAULT_SRC}"
fi
SITE_SRC="$(cd "${SITE_SRC}" && pwd)"

[[ -f "${SITE_SRC}/index.html" && -d "${SITE_SRC}/assets" ]] \
  || die "source '${SITE_SRC}' does not look like the website/ folder (need index.html and assets/)"

# Resolve root to an absolute path even if it does not exist yet.
if [[ "${SITE_ROOT}" != /* ]]; then
  SITE_ROOT="$(pwd)/${SITE_ROOT}"
fi
SITE_ROOT="$(printf '%s\n' "${SITE_ROOT}" | sed 's:/*$::')"

if [[ -z "${COMPOSE_DIR}" ]]; then
  COMPOSE_DIR="${SITE_ROOT}-compose"
fi
if [[ "${COMPOSE_DIR}" != /* ]]; then
  COMPOSE_DIR="$(pwd)/${COMPOSE_DIR}"
fi

SAFE_NAME="$(printf '%s' "${DOMAIN}" | tr '[:upper:]' '[:lower:]')"
STATE_FILE="${STATE_DIR}/state"
# State is keyed by domain so more than one host can be managed later.
STATE_FILE_DOMAIN="${STATE_DIR}/${SAFE_NAME}.state"

have_cmd() { command -v "$1" >/dev/null 2>&1; }

require_cmds() {
  local missing=()
  local c
  for c in "$@"; do
    have_cmd "${c}" || missing+=("${c}")
  done
  if [[ ${#missing[@]} -gt 0 ]]; then
    die "missing required command(s): ${missing[*]}"
  fi
}

is_root() { [[ "$(id -u)" -eq 0 ]]; }

maybe_sudo() {
  if is_root; then
    "$@"
  elif have_cmd sudo; then
    sudo "$@"
  else
    die "this step needs root (install sudo or re-run as root): $*"
  fi
}

# Like run, but prefix with sudo when not root.
run_root() {
  if is_dry; then
    if is_root; then
      printf 'dry-run: %s\n' "$*"
    else
      printf 'dry-run: sudo %s\n' "$*"
    fi
    return 0
  fi
  maybe_sudo "$@"
}

# ---------------------------------------------------------------------------
# Small helpers
# ---------------------------------------------------------------------------

render_template() {
  local src="$1" dest="$2"
  local tmp
  tmp="$(mktemp)"
  sed \
    -e "s|__SITE_HOST__|${DOMAIN}|g" \
    -e "s|__SITE_ROOT__|${SITE_ROOT}|g" \
    -e "s|__PUBLISH_PORT__|${PUBLISH_PORT}|g" \
    "${src}" > "${tmp}"
  if is_dry; then
    printf 'dry-run: write %s from %s\n' "${dest}" "${src}"
    rm -f "${tmp}"
    return 0
  fi
  maybe_sudo mkdir -p "$(dirname "${dest}")"
  maybe_sudo cp "${tmp}" "${dest}"
  maybe_sudo chmod 0644 "${dest}"
  rm -f "${tmp}"
}

backup_file() {
  local path="$1"
  if is_dry; then
    if [[ -e "${path}" ]]; then
      printf 'dry-run: backup %s to %s/\n' "${path}" "${BACKUP_BASE}"
    fi
    return 0
  fi
  if [[ ! -e "${path}" ]]; then
    return 0
  fi
  local stamp dest
  stamp="$(date +%Y%m%d-%H%M%S)"
  dest="${BACKUP_BASE}/${stamp}/$(basename "${path}")"
  maybe_sudo mkdir -p "$(dirname "${dest}")"
  maybe_sudo cp -a "${path}" "${dest}"
  log "backup: ${path} -> ${dest}"
}

write_state() {
  local file="${STATE_FILE_DOMAIN}"
  if is_dry; then
    printf 'dry-run: write state %s\n' "${file}"
    return 0
  fi
  local tmp
  tmp="$(mktemp)"
  cat > "${tmp}" <<EOF
domain=${DOMAIN}
root=${SITE_ROOT}
proxy=${CHOSEN_PROXY}
config_path=${CONFIG_PATH}
config_link=${CONFIG_LINK}
compose_dir=${COMPOSE_DIR}
publish_port=${PUBLISH_PORT}
source=${SITE_SRC}
updated=$(date -Iseconds)
EOF
  maybe_sudo mkdir -p "${STATE_DIR}"
  maybe_sudo cp "${tmp}" "${file}"
  maybe_sudo chmod 0644 "${file}"
  # Keep a pointer at the generic path for the most recent domain.
  maybe_sudo cp "${file}" "${STATE_FILE}"
  rm -f "${tmp}"
}

# ---------------------------------------------------------------------------
# Prerequisite checks
# ---------------------------------------------------------------------------

check_prereqs() {
  info "checking prerequisites"
  require_cmds rsync sed mktemp date
  if ! have_cmd curl && ! have_cmd ss && ! have_cmd ip; then
    warn "curl, ss and ip are all missing; detection and verify will be limited"
  fi
  if ! have_cmd curl; then
    warn "curl not found; HTTPS verification will be skipped"
  fi
  if ! have_cmd ss && ! have_cmd lsof; then
    warn "ss not found; port detection will rely on docker (if available)"
  fi
  if [[ "${MODE}" == "apply" && "${ACTION}" != "update" ]] && ! is_root && ! have_cmd sudo; then
    die "--apply needs root privileges (no sudo found)"
  fi
  if is_dry; then
    ok "dry-run mode (no changes will be made)"
  else
    ok "apply mode"
  fi
  if ! is_root; then
    log "running as $(id -un); privileged steps will use sudo"
  fi
  log "domain:     ${DOMAIN}"
  log "web root:   ${SITE_ROOT}"
  log "source:     ${SITE_SRC}"
  log "proxy:      ${PROXY}"
  log "action:     ${ACTION}"
}

# ---------------------------------------------------------------------------
# Ingress detection
# ---------------------------------------------------------------------------

ss_listen() {
  local out=""
  if have_cmd ss; then
    out="$(ss -ltnp 2>/dev/null || true)"
    # Unprivileged ss often lists ports 80/443 but hides *those* process
    # names. Other listeners may still show pid=, so only inspect :80/:443.
    web="$(printf '%s\n' "${out}" | grep -E ':(80|443)\b' || true)"
    if [[ -z "${out}" || -z "${web}" || "${web}" != *pid=* ]]; then
      out="$(maybe_sudo ss -ltnp 2>/dev/null || printf '%s\n' "${out}")"
    fi
    printf '%s\n' "${out}"
  elif have_cmd lsof; then
    lsof -nP -iTCP -sTCP:LISTEN 2>/dev/null || maybe_sudo lsof -nP -iTCP -sTCP:LISTEN 2>/dev/null || true
  fi
}

docker_ps() {
  if have_cmd docker; then
    docker ps --format '{{.Names}}\t{{.Image}}\t{{.Ports}}' 2>/dev/null || true
  fi
}

# Classify a docker image/name string into a known ingress type.
classify_image() {
  local text
  text="$(printf '%s' "$1" | tr '[:upper:]' '[:lower:]')"
  case "${text}" in
    *nginx-proxy-manager*) printf 'npm' ;;
    *nginxproxy/nginx-proxy*|*jwilder/nginx-proxy*|*nginx-proxy:*) printf 'nginx-proxy' ;;
    *traefik*) printf 'traefik' ;;
    *caddy*) printf 'caddy-docker' ;;
    *nginx*) printf 'nginx-docker' ;;
    *) printf '' ;;
  esac
}

detect_ingress() {
  info "detecting what owns ports 80 and 443"
  local listen docker_out
  listen="$(ss_listen || true)"
  docker_out="$(docker_ps || true)"

  local host_caddy=0 host_nginx=0 docker_on_web=0
  if printf '%s\n' "${listen}" | grep -E ':(80|443)\b' | grep -qiE 'caddy'; then
    host_caddy=1
  fi
  if printf '%s\n' "${listen}" | grep -E ':(80|443)\b' | grep -qiE 'nginx'; then
    host_nginx=1
  fi
  if printf '%s\n' "${listen}" | grep -E ':(80|443)\b' | grep -qiE 'docker-proxy|docker-pr'; then
    docker_on_web=1
  fi

  local docker_kind="" docker_name="" line name image ports kind
  if [[ -n "${docker_out}" ]]; then
    while IFS=$'\t' read -r name image ports; do
      [[ -n "${name}" ]] || continue
      kind="$(classify_image "${name} ${image}")"
      if [[ -z "${kind}" ]]; then
        continue
      fi
      # Prefer a container that actually publishes 80/443.
      if printf '%s' "${ports}" | grep -qE ':(80|443)->'; then
        docker_kind="${kind}"
        docker_name="${name} (${image})"
        docker_on_web=1
        break
      fi
      # Remember the first match in case ports are on a shared network only.
      if [[ -z "${docker_kind}" ]]; then
        docker_kind="${kind}"
        docker_name="${name} (${image})"
      fi
    done <<< "${docker_out}"
  fi

  if [[ -n "${listen}" ]]; then
    log "listeners on 80/443:"
    printf '%s\n' "${listen}" | grep -E ':(80|443)\b' || log "  (none found)"
  else
    log "could not list listeners (ss/lsof missing or empty)"
  fi
  if [[ -n "${docker_out}" ]]; then
    log "docker containers:"
    printf '%s\n' "${docker_out}" | sed 's/^/  /'
  elif have_cmd docker; then
    log "docker is installed but no running containers were listed"
  else
    log "docker not found"
  fi

  if [[ "${host_caddy}" -eq 1 ]]; then
    DETECTED_INGRESS="caddy"
    DETECTED_DETAIL="host Caddy process listening on port 80 or 443"
  elif [[ "${host_nginx}" -eq 1 ]]; then
    DETECTED_INGRESS="nginx"
    DETECTED_DETAIL="host nginx process listening on port 80 or 443"
  elif [[ "${docker_kind}" == "traefik" ]]; then
    DETECTED_INGRESS="traefik"
    DETECTED_DETAIL="Traefik container: ${docker_name}"
  elif [[ "${docker_kind}" == "npm" ]]; then
    DETECTED_INGRESS="npm"
    DETECTED_DETAIL="Nginx Proxy Manager container: ${docker_name}"
  elif [[ "${docker_kind}" == "nginx-proxy" ]]; then
    DETECTED_INGRESS="nginx-proxy"
    DETECTED_DETAIL="nginx-proxy container: ${docker_name}"
  elif [[ "${docker_kind}" == "caddy-docker" ]]; then
    DETECTED_INGRESS="caddy-docker"
    DETECTED_DETAIL="Caddy container: ${docker_name}"
  elif [[ "${docker_kind}" == "nginx-docker" && "${docker_on_web}" -eq 1 ]]; then
    DETECTED_INGRESS="nginx-docker"
    DETECTED_DETAIL="nginx container publishing 80 or 443: ${docker_name}"
  elif [[ "${docker_kind}" == "nginx-docker" ]]; then
    DETECTED_INGRESS="unknown-docker"
    DETECTED_DETAIL="nginx container without published 80/443: ${docker_name}"
  elif printf '%s\n' "${listen}" | grep -qE ':(80|443)\b'; then
    DETECTED_INGRESS="unknown"
    DETECTED_DETAIL="something is listening on 80 or 443, but it was not recognized"
  else
    DETECTED_INGRESS="none"
    DETECTED_DETAIL="nothing is listening on ports 80 or 443"
  fi
  ok "detected ingress: ${DETECTED_INGRESS} (${DETECTED_DETAIL})"
}

choose_proxy() {
  case "${PROXY}" in
    caddy|nginx|nginx-container)
      CHOSEN_PROXY="${PROXY}"
      if [[ "${DETECTED_INGRESS}" == "caddy" && "${CHOSEN_PROXY}" != "caddy" ]]; then
        warn "host Caddy owns 80/443, but --proxy ${CHOSEN_PROXY} was forced"
      fi
      if [[ "${DETECTED_INGRESS}" == "nginx" && "${CHOSEN_PROXY}" != "nginx" ]]; then
        warn "host nginx owns 80/443, but --proxy ${CHOSEN_PROXY} was forced"
      fi
      ;;
    auto)
      case "${DETECTED_INGRESS}" in
        caddy)
          CHOSEN_PROXY="caddy"
          ;;
        nginx)
          CHOSEN_PROXY="nginx"
          ;;
        none)
          CHOSEN_PROXY="manual"
          MANUAL_REQUIRED=1
          ;;
        traefik|npm|nginx-proxy|caddy-docker|nginx-docker|unknown-docker|unknown)
          CHOSEN_PROXY="manual"
          MANUAL_REQUIRED=1
          ;;
        *)
          CHOSEN_PROXY="manual"
          MANUAL_REQUIRED=1
          ;;
      esac
      ;;
  esac
  log "chosen proxy mode: ${CHOSEN_PROXY}"
}

# ---------------------------------------------------------------------------
# DNS
# ---------------------------------------------------------------------------

collect_local_ips() {
  {
    if have_cmd hostname; then
      # shellcheck disable=SC2046
      hostname -I 2>/dev/null || true
    fi
    if have_cmd ip; then
      ip -4 -o addr show 2>/dev/null | awk '{print $4}' | cut -d/ -f1 || true
    fi
  } | tr ' ' '\n' | awk 'NF && $1 != "127.0.0.1"' | sort -u
}

lookup_dns_ips() {
  local host="$1"
  if have_cmd dig; then
    {
      dig +short A "${host}" 2>/dev/null || true
      dig +short AAAA "${host}" 2>/dev/null || true
    } | awk 'NF && $1 !~ /\.$/' 
  elif have_cmd getent; then
    getent ahosts "${host}" 2>/dev/null | awk '{print $1}' | sort -u
  elif have_cmd python3; then
    python3 - "${host}" <<'PY' 2>/dev/null || true
import socket, sys
host = sys.argv[1]
seen = set()
try:
    for fam, _, _, _, addr in socket.getaddrinfo(host, None):
        ip = addr[0]
        if ip not in seen:
            seen.add(ip)
            print(ip)
except Exception:
    pass
PY
  fi
}

lookup_public_ip() {
  local url
  if ! have_cmd curl; then
    return 0
  fi
  for url in \
    "https://api.ipify.org" \
    "https://ifconfig.me/ip" \
    "https://icanhazip.com"; do
    if curl -4 -fsS --max-time 5 "${url}" 2>/dev/null | awk 'NF{print $1; exit}'; then
      return 0
    fi
  done
}

check_dns() {
  info "checking DNS for ${DOMAIN}"
  DNS_IPS="$(lookup_dns_ips "${DOMAIN}" | sort -u | tr '\n' ' ' | sed 's/[[:space:]]*$//')"
  PUBLIC_IP="$(lookup_public_ip | tr -d '[:space:]' || true)"
  local local_ips
  local_ips="$(collect_local_ips | tr '\n' ' ' | sed 's/[[:space:]]*$//')"

  if [[ -z "${DNS_IPS}" ]]; then
    DNS_NOTE="does not resolve yet"
    warn "${DOMAIN} does not resolve. Create an A/AAAA or CNAME record before certificates will work."
    return 0
  fi
  log "DNS addresses: ${DNS_IPS}"
  if [[ -n "${PUBLIC_IP}" ]]; then
    log "server public IPv4: ${PUBLIC_IP}"
  fi
  if [[ -n "${local_ips}" ]]; then
    log "server local IPv4:  ${local_ips}"
  fi

  local ip match=0
  for ip in ${DNS_IPS}; do
    if [[ -n "${PUBLIC_IP}" && "${ip}" == "${PUBLIC_IP}" ]]; then
      match=1
    fi
    case " ${local_ips} " in
      *" ${ip} "*) match=1 ;;
    esac
  done
  if [[ "${match}" -eq 1 ]]; then
    DNS_NOTE="resolves to this server"
    ok "DNS for ${DOMAIN} points at this server"
  else
    DNS_NOTE="resolves, but not to this server's detected addresses"
    warn "DNS for ${DOMAIN} is ${DNS_IPS}, which does not match this server's public (${PUBLIC_IP:-unknown}) or local addresses. Continue, but certificates and external access may fail."
  fi
}

# ---------------------------------------------------------------------------
# File sync
# ---------------------------------------------------------------------------

sync_files() {
  info "syncing site files to ${SITE_ROOT}"
  if [[ ! -d "${SITE_ROOT}" ]]; then
    run_root mkdir -p "${SITE_ROOT}"
  elif [[ -d "${SITE_ROOT}" ]] && [[ -n "$(ls -A "${SITE_ROOT}" 2>/dev/null || true)" ]]; then
    local stamp
    stamp="$(date +%Y%m%d-%H%M%S)"
    if is_dry; then
      printf 'dry-run: backup existing web root to %s/%s/\n' "${BACKUP_BASE}" "${stamp}"
    else
      maybe_sudo mkdir -p "${BACKUP_BASE}/${stamp}/site"
      maybe_sudo rsync -a "${SITE_ROOT}/" "${BACKUP_BASE}/${stamp}/site/"
      log "backup: ${SITE_ROOT}/ -> ${BACKUP_BASE}/${stamp}/site/"
    fi
  fi

  if is_dry; then
    rsync -anc --delete \
      --exclude=README.md \
      --exclude=DEPLOY.md \
      --exclude='*.md' \
      --exclude=deploy/ \
      "${SITE_SRC}/" "${SITE_ROOT}/" || true
    printf 'dry-run: rsync -a --delete (excluding docs and deploy/) %s/ -> %s/\n' "${SITE_SRC}" "${SITE_ROOT}"
    return 0
  fi

  maybe_sudo rsync -a --delete \
    --exclude=README.md \
    --exclude=DEPLOY.md \
    --exclude='*.md' \
    --exclude=deploy/ \
    "${SITE_SRC}/" "${SITE_ROOT}/"
  maybe_sudo chmod -R a+rX "${SITE_ROOT}"
  ok "files synced to ${SITE_ROOT}"
}

# ---------------------------------------------------------------------------
# Caddy
# ---------------------------------------------------------------------------

find_caddyfile() {
  local exec_start=""
  if have_cmd systemctl; then
    exec_start="$(systemctl show caddy -p ExecStart --value 2>/dev/null || true)"
  fi
  if [[ "${exec_start}" =~ --config[[:space:]]+([^[:space:]]+) ]]; then
    printf '%s\n' "${BASH_REMATCH[1]}"
    return 0
  fi
  local candidate
  for candidate in /etc/caddy/Caddyfile /usr/local/etc/caddy/Caddyfile; do
    if [[ -f "${candidate}" ]]; then
      printf '%s\n' "${candidate}"
      return 0
    fi
  done
  # Last resort if caddy is installed but no file exists yet.
  if have_cmd caddy; then
    printf '%s\n' "/etc/caddy/Caddyfile"
    return 0
  fi
  return 1
}

# If the main Caddyfile already imports a directory, return a target path
# inside that directory. Otherwise empty (we will not edit the Caddyfile).
caddy_import_target() {
  local caddyfile="$1"
  [[ -f "${caddyfile}" ]] || return 0
  local line dir dest caddy_dir
  caddy_dir="$(dirname "${caddyfile}")"
  # Collect import paths, first match wins.
  while IFS= read -r line; do
    # Skip comments.
    [[ "${line}" =~ ^[[:space:]]*# ]] && continue
    if [[ "${line}" =~ import[[:space:]]+([^[:space:]]+) ]]; then
      dest="${BASH_REMATCH[1]}"
      # Make relative imports absolute from the Caddyfile directory.
      if [[ "${dest}" != /* ]]; then
        dest="${caddy_dir}/${dest}"
      fi
      if [[ "${dest}" == *'*'* ]]; then
        dir="$(dirname "${dest}")"
        printf '%s/%s.caddy\n' "${dir}" "${SAFE_NAME}"
        return 0
      fi
      # import of a specific file/dir without glob: if it is a directory, use it.
      if [[ -d "${dest}" ]]; then
        printf '%s/%s.caddy\n' "${dest}" "${SAFE_NAME}"
        return 0
      fi
    fi
  done < "${caddyfile}"
}

configure_caddy() {
  info "preparing a separate Caddy snippet for ${DOMAIN}"
  if ! have_cmd caddy; then
    if is_dry; then
      warn "caddy is not installed; the plan below assumes you will install it before --apply"
    else
      die "caddy is not installed (install it, or pass --proxy to use something else)"
    fi
  fi

  local caddyfile import_target snippet
  caddyfile="$(find_caddyfile || true)"
  if [[ -z "${caddyfile}" ]]; then
    die "could not find a Caddyfile (looked at systemd ExecStart and /etc/caddy/Caddyfile)"
  fi
  log "Caddyfile: ${caddyfile}"

  import_target="$(caddy_import_target "${caddyfile}" || true)"
  snippet="/etc/caddy/sites/${SAFE_NAME}.caddy"

  if [[ -n "${import_target}" ]]; then
    CONFIG_PATH="${import_target}"
    log "main Caddyfile already imports a directory; will write ${CONFIG_PATH}"
  else
    CONFIG_PATH="${snippet}"
    MANUAL_REQUIRED=1
    warn "the main Caddyfile does not import a snippet directory."
    warn "this script will write ${CONFIG_PATH} and will NOT edit ${caddyfile}."
    warn "add exactly this line to ${caddyfile}, then reload:"
    log "    import ${CONFIG_PATH}"
  fi

  # Refuse to overwrite a file that does not look like ours, unless it already
  # contains this domain as a site address.
  if [[ -f "${CONFIG_PATH}" ]] && ! grep -q "${DOMAIN}" "${CONFIG_PATH}" 2>/dev/null; then
    die "refusing to overwrite ${CONFIG_PATH} (it does not mention ${DOMAIN})"
  fi

  backup_file "${CONFIG_PATH}"
  render_template "${SCRIPT_DIR}/Caddyfile.snippet" "${CONFIG_PATH}"

  if [[ -n "${import_target}" ]]; then
    validate_reload_caddy "${caddyfile}" "${CONFIG_PATH}"
  else
    log "skipping automatic reload until ${caddyfile} imports ${CONFIG_PATH}"
  fi
}

validate_reload_caddy() {
  local caddyfile="$1" written="$2"
  if is_dry; then
    printf 'dry-run: caddy validate --config %s && caddy reload --config %s\n' "${caddyfile}" "${caddyfile}"
    return 0
  fi
  if ! maybe_sudo caddy validate --config "${caddyfile}"; then
    warn "caddy validate failed; restoring previous snippet"
    rollback_file "${written}"
    die "caddy validate failed; previous config restored"
  fi
  local running=0
  if pgrep -x caddy >/dev/null 2>&1 || { have_cmd systemctl && systemctl is-active --quiet caddy 2>/dev/null; }; then
    running=1
  fi
  if [[ "${running}" -eq 0 ]]; then
    warn "caddy is installed but not running. Not starting it automatically."
    warn "start it yourself after review: sudo systemctl start caddy"
    return 0
  fi
  if maybe_sudo caddy reload --config "${caddyfile}"; then
    ok "caddy reloaded"
    return 0
  fi
  # Fallback to systemd reload if the caddy CLI reload failed.
  if have_cmd systemctl && maybe_sudo systemctl reload caddy; then
    ok "caddy reloaded via systemd"
    return 0
  fi
  warn "caddy reload failed; restoring previous snippet"
  rollback_file "${written}"
  maybe_sudo caddy reload --config "${caddyfile}" 2>/dev/null || maybe_sudo systemctl reload caddy 2>/dev/null || true
  die "caddy reload failed; previous config restored"
}

# ---------------------------------------------------------------------------
# nginx (host)
# ---------------------------------------------------------------------------

nginx_conf_dest() {
  if [[ -d /etc/nginx/sites-available && -d /etc/nginx/sites-enabled ]]; then
    printf '%s\n' "/etc/nginx/sites-available/${SAFE_NAME}"
    return 0
  fi
  if [[ -d /etc/nginx/conf.d ]]; then
    printf '%s\n' "/etc/nginx/conf.d/${SAFE_NAME}.conf"
    return 0
  fi
  return 1
}

certs_exist() {
  [[ -f "/etc/letsencrypt/live/${DOMAIN}/fullchain.pem" \
    && -f "/etc/letsencrypt/live/${DOMAIN}/privkey.pem" ]]
}

configure_nginx() {
  info "preparing a separate nginx server block for ${DOMAIN}"
  if ! have_cmd nginx; then
    if is_dry; then
      warn "nginx is not installed; the plan below assumes you will install it before --apply"
    else
      die "nginx is not installed (install it, or pass --proxy to use something else)"
    fi
  fi

  local dest
  dest="$(nginx_conf_dest || true)"
  [[ -n "${dest}" ]] || die "could not find /etc/nginx/sites-available or /etc/nginx/conf.d"
  CONFIG_PATH="${dest}"
  if [[ -d /etc/nginx/sites-available && -d /etc/nginx/sites-enabled ]]; then
    CONFIG_LINK="/etc/nginx/sites-enabled/${SAFE_NAME}"
  fi

  if [[ -f "${CONFIG_PATH}" ]] && ! grep -q "${DOMAIN}" "${CONFIG_PATH}" 2>/dev/null; then
    die "refusing to overwrite ${CONFIG_PATH} (it does not mention ${DOMAIN})"
  fi

  local template="${SCRIPT_DIR}/nginx.conf"
  if certs_exist; then
    CERT_STATUS="present"
    log "found Let's Encrypt certificate for ${DOMAIN}"
  else
    CERT_STATUS="missing"
    template="${SCRIPT_DIR}/nginx-http.conf"
    warn "no certificate at /etc/letsencrypt/live/${DOMAIN}/; writing an HTTP-only server block."
    warn "after DNS points here, issue a certificate and re-run with --apply, for example:"
    log "    sudo certbot certonly --webroot -w ${SITE_ROOT} -d ${DOMAIN}"
    log "    sudo ${SCRIPT_DIR}/deploy.sh --domain ${DOMAIN} --root ${SITE_ROOT} --proxy nginx --apply"
  fi

  backup_file "${CONFIG_PATH}"
  render_template "${template}" "${CONFIG_PATH}"

  if [[ -n "${CONFIG_LINK}" ]]; then
    if [[ -e "${CONFIG_LINK}" && ! -L "${CONFIG_LINK}" ]]; then
      die "refusing to replace ${CONFIG_LINK} (it is not a symlink this script would have created)"
    fi
    if is_dry; then
      printf 'dry-run: ln -sfn %s %s\n' "${CONFIG_PATH}" "${CONFIG_LINK}"
    else
      maybe_sudo ln -sfn "${CONFIG_PATH}" "${CONFIG_LINK}"
    fi
  fi

  validate_reload_nginx "${CONFIG_PATH}"
}

validate_reload_nginx() {
  local written="$1"
  if is_dry; then
    printf 'dry-run: nginx -t && systemctl reload nginx (or nginx -s reload)\n'
    return 0
  fi
  if ! maybe_sudo nginx -t; then
    warn "nginx -t failed; restoring previous server block"
    rollback_file "${written}"
    if [[ -n "${CONFIG_LINK}" && -L "${CONFIG_LINK}" ]] && [[ ! -e "${written}" ]]; then
      maybe_sudo rm -f "${CONFIG_LINK}"
    fi
    die "nginx -t failed; previous config restored"
  fi
  if have_cmd systemctl && systemctl is-active --quiet nginx 2>/dev/null; then
    if maybe_sudo systemctl reload nginx; then
      ok "nginx reloaded"
      return 0
    fi
  elif maybe_sudo nginx -s reload 2>/dev/null; then
    ok "nginx reloaded"
    return 0
  else
    warn "nginx is installed but not running. Not starting it automatically."
    warn "start it yourself after review: sudo systemctl start nginx"
    return 0
  fi
  warn "nginx reload failed; restoring previous server block"
  rollback_file "${written}"
  maybe_sudo nginx -t && maybe_sudo systemctl reload nginx 2>/dev/null || maybe_sudo nginx -s reload 2>/dev/null || true
  die "nginx reload failed; previous config restored"
}

# ---------------------------------------------------------------------------
# nginx-container
# ---------------------------------------------------------------------------

docker_compose_cmd() {
  if have_cmd docker && docker compose version >/dev/null 2>&1; then
    printf 'docker compose'
    return 0
  fi
  if have_cmd docker-compose; then
    printf 'docker-compose'
    return 0
  fi
  return 1
}

configure_nginx_container() {
  info "preparing an nginx:alpine container for ${DOMAIN}"
  local compose_bin=""
  if ! have_cmd docker; then
    if is_dry; then
      warn "docker is not installed; the plan below assumes you will install it before --apply"
    else
      die "docker is not installed (needed for --proxy nginx-container)"
    fi
  else
    compose_bin="$(docker_compose_cmd || true)"
    if [[ -z "${compose_bin}" ]]; then
      if is_dry; then
        warn "docker compose is not available; install the compose plugin or docker-compose before --apply"
        compose_bin="docker compose"
      else
        die "docker compose is not available (install the compose plugin or docker-compose)"
      fi
    fi
  fi
  if [[ -z "${compose_bin}" ]]; then
    compose_bin="docker compose"
  fi

  CONFIG_PATH="${COMPOSE_DIR}/docker-compose.yml"
  if [[ -f "${CONFIG_PATH}" ]] && ! grep -q "dewtype-site" "${CONFIG_PATH}" 2>/dev/null; then
    die "refusing to overwrite ${CONFIG_PATH} (it does not look like this script's compose file)"
  fi

  backup_file "${CONFIG_PATH}"
  if is_dry; then
    printf 'dry-run: mkdir -p %s\n' "${COMPOSE_DIR}"
    printf 'dry-run: write %s and copy nginx-container.default.conf there\n' "${CONFIG_PATH}"
    printf 'dry-run: %s -f %s up -d  (only the dewtype-site container)\n' "${compose_bin}" "${CONFIG_PATH}"
  else
    maybe_sudo mkdir -p "${COMPOSE_DIR}"
    render_template "${SCRIPT_DIR}/docker-compose.yml" "${CONFIG_PATH}"
    maybe_sudo cp "${SCRIPT_DIR}/nginx-container.default.conf" "${COMPOSE_DIR}/nginx-container.default.conf"
    maybe_sudo chmod 0644 "${COMPOSE_DIR}/nginx-container.default.conf"
    # Compose must see the file as the invoking user; use sudo when needed.
    if is_root; then
      docker compose -f "${CONFIG_PATH}" up -d
    else
      maybe_sudo docker compose -f "${CONFIG_PATH}" up -d
    fi
    ok "dewtype-site container is up (127.0.0.1:${PUBLISH_PORT})"
  fi
  log "point the existing reverse proxy at http://127.0.0.1:${PUBLISH_PORT}"
  log "optional Traefik labels are commented in ${CONFIG_PATH}; fill them in from your existing Traefik setup if you use Traefik"
}

# ---------------------------------------------------------------------------
# Rollback helpers
# ---------------------------------------------------------------------------

# The most recent backup of this filename, if any.
latest_backup_of() {
  local base="$1"
  local name
  name="$(basename "${base}")"
  [[ -d "${BACKUP_BASE}" ]] || return 1
  # shellcheck disable=SC2012
  ls -1d "${BACKUP_BASE}"/*/ 2>/dev/null | sort | tail -n 1 | while read -r dir; do
    if [[ -e "${dir}${name}" ]]; then
      printf '%s%s\n' "${dir}" "${name}"
    fi
  done
}

rollback_file() {
  local path="$1"
  local prev
  prev="$(latest_backup_of "${path}" || true)"
  if [[ -n "${prev}" && -e "${prev}" ]]; then
    maybe_sudo cp -a "${prev}" "${path}"
    log "restored ${path} from ${prev}"
  else
    maybe_sudo rm -f "${path}"
    log "removed newly written ${path} (no previous version)"
  fi
}

# ---------------------------------------------------------------------------
# Manual instructions for ingress we will not reconfigure
# ---------------------------------------------------------------------------

print_manual_steps() {
  cat <<EOF

MANUAL STEPS REQUIRED
---------------------
Site files are in place at: ${SITE_ROOT}
Detected ingress: ${DETECTED_INGRESS} (${DETECTED_DETAIL})

This script will not edit that proxy. Do one of the following.

EOF
  case "${DETECTED_INGRESS}" in
    caddy)
      cat <<EOF
Host Caddy was detected, but the main Caddyfile does not import a snippet
directory. Add this single line to the Caddyfile, then reload:

  import ${CONFIG_PATH:-/etc/caddy/sites/${SAFE_NAME}.caddy}

  caddy validate --config /etc/caddy/Caddyfile
  caddy reload --config /etc/caddy/Caddyfile
EOF
      ;;
    caddy-docker)
      cat <<EOF
Caddy is running in a container. Do not write to the host /etc/caddy unless
that directory is bind-mounted into the container.

1. Inspect the container mounts:  docker inspect <caddy-container>
2. Copy website/deploy/Caddyfile.snippet onto the mounted config, replacing
   __SITE_HOST__ with ${DOMAIN} and __SITE_ROOT__ with ${SITE_ROOT}.
3. Mount ${SITE_ROOT} into the container at the same path (read-only).
4. Reload only that container, for example:
     docker exec <caddy-container> caddy reload --config /etc/caddy/Caddyfile
   Do not restart unrelated containers.
EOF
      ;;
    nginx-docker)
      cat <<EOF
nginx is running in a container as the ingress. Do not overwrite its existing
site configs.

1. Inspect mounts:  docker inspect <nginx-container>
2. Copy website/deploy/nginx.conf (or nginx-http.conf if there is no
   certificate yet) into a *new* file on a mounted conf directory, replacing
   __SITE_HOST__ with ${DOMAIN} and __SITE_ROOT__ with ${SITE_ROOT}.
3. Mount ${SITE_ROOT} into the container at the same path (read-only).
4. Validate and reload only that container:
     docker exec <nginx-container> nginx -t
     docker exec <nginx-container> nginx -s reload
EOF
      ;;
    traefik)
      cat <<EOF
Traefik is in front of this host. A safe automated write is not possible
because the Docker network, entrypoints and cert resolver are local choices.

Recommended path:

  sudo ${SCRIPT_DIR}/deploy.sh --domain ${DOMAIN} --root ${SITE_ROOT} \\
    --proxy nginx-container --apply

Then either:

- Add a Traefik file/provider router for Host(\`${DOMAIN}\`) to
  http://127.0.0.1:${PUBLISH_PORT}, using the same entrypoints and
  cert resolver as your other sites, or
- Uncomment and fill in the Traefik labels and external network in
  ${COMPOSE_DIR}/docker-compose.yml (from your existing Traefik setup),
  then run:  docker compose -f ${COMPOSE_DIR}/docker-compose.yml up -d
  (this recreates only dewtype-site).
EOF
      ;;
    npm)
      cat <<EOF
Nginx Proxy Manager is in front of this host. In the NPM UI, add a Proxy
Host:

  Domain names:  ${DOMAIN}
  Scheme:        http
  Forward host:  127.0.0.1
  Forward port:  ${PUBLISH_PORT}
  Websockets:    off
  SSL:           request or assign a certificate the same way as your other hosts

First start the static container, if it is not already running:

  sudo ${SCRIPT_DIR}/deploy.sh --domain ${DOMAIN} --root ${SITE_ROOT} \\
    --proxy nginx-container --apply
EOF
      ;;
    nginx-proxy)
      cat <<EOF
jwilder/nginx-proxy (or nginxproxy/nginx-proxy) is in front of this host.
Start the static container on the same Docker network, then give it the
VIRTUAL_HOST environment variable (and HTTPS_HOST / LETSENCRYPT_* if you
use the companion). This script will not invent those values.

  sudo ${SCRIPT_DIR}/deploy.sh --domain ${DOMAIN} --root ${SITE_ROOT} \\
    --proxy nginx-container --apply

Add, for example, to ${COMPOSE_DIR}/docker-compose.yml under dewtype-site:

  environment:
    VIRTUAL_HOST: ${DOMAIN}
  networks:
    - proxy

and attach it to the existing nginx-proxy network. Recreate only dewtype-site.
EOF
      ;;
    none)
      cat <<EOF
Nothing is listening on ports 80 or 443. This script will not bind those
ports automatically.

Pick one:

- Install Caddy or nginx on the host, then re-run with
  --proxy caddy  or  --proxy nginx  and --apply.
- Or start a loopback container and put a proxy in front of it later:

  sudo ${SCRIPT_DIR}/deploy.sh --domain ${DOMAIN} --root ${SITE_ROOT} \\
    --proxy nginx-container --apply
EOF
      ;;
    *)
      cat <<EOF
The process on ports 80/443 was not recognized. Inspect it, then either:

- Re-run with an explicit --proxy caddy|nginx|nginx-container if that
  matches what you already run, or
- Add ${DOMAIN} to your existing proxy, serving files from ${SITE_ROOT}
  (or proxying to http://127.0.0.1:${PUBLISH_PORT} after starting
  --proxy nginx-container).

Do not install a second server on 80/443 next to the one that already exists.
EOF
      ;;
  esac
  cat <<EOF

Templates you can copy from:

  ${SCRIPT_DIR}/Caddyfile.snippet
  ${SCRIPT_DIR}/nginx.conf
  ${SCRIPT_DIR}/nginx-http.conf
  ${SCRIPT_DIR}/docker-compose.yml
EOF
}

# ---------------------------------------------------------------------------
# Verify
# ---------------------------------------------------------------------------

curl_code() {
  local url="$1" extra=() code
  shift
  extra=("$@")
  code="$(curl -sS -o /dev/null -w '%{http_code}' --max-time 15 "${extra[@]}" "${url}" 2>/dev/null || true)"
  if [[ ! "${code}" =~ ^[0-9]{3}$ ]]; then
    code="000"
  fi
  printf '%s\n' "${code}"
}

verify_site() {
  info "verifying"
  if ! have_cmd curl; then
    warn "curl not found; skip live checks"
    return 0
  fi

  local listen="" local80=0 local443=0
  listen="$(ss_listen || true)"
  if printf '%s\n' "${listen}" | grep -qE ':80\b'; then
    local80=1
  fi
  if printf '%s\n' "${listen}" | grep -qE ':443\b'; then
    local443=1
  fi

  if is_dry; then
    printf 'dry-run: curl -sI https://%s/\n' "${DOMAIN}"
    printf 'dry-run: curl -sI http://%s/\n' "${DOMAIN}"
    if [[ "${CHOSEN_PROXY}" == "nginx-container" ]]; then
      printf 'dry-run: curl -sI http://127.0.0.1:%s/\n' "${PUBLISH_PORT}"
    fi
    if [[ "${local80}" -eq 1 ]]; then
      printf 'dry-run: curl -sI --resolve %s:80:127.0.0.1 http://%s/\n' "${DOMAIN}" "${DOMAIN}"
    fi
    if [[ "${local443}" -eq 1 ]]; then
      printf 'dry-run: curl -sI --resolve %s:443:127.0.0.1 https://%s/\n' "${DOMAIN}" "${DOMAIN}"
    fi
    return 0
  fi

  local url code ok_url="" ok_extra=()
  record() {
    local rec_label="$1" rec_url="$2" rec_code="$3"
    shift 3
    VERIFY_LINES+=("${rec_label} -> ${rec_code}")
    log "  ${rec_label} -> ${rec_code}"
    if [[ "${rec_code}" == "200" && -z "${ok_url}" ]]; then
      ok_url="${rec_url}"
      ok_extra=("$@")
    fi
  }

  code="$(curl_code "https://${DOMAIN}/")"
  record "https://${DOMAIN}/" "https://${DOMAIN}/" "${code}"
  code="$(curl_code "http://${DOMAIN}/")"
  record "http://${DOMAIN}/" "http://${DOMAIN}/" "${code}"
  if [[ "${CHOSEN_PROXY}" == "nginx-container" ]]; then
    url="http://127.0.0.1:${PUBLISH_PORT}/"
    code="$(curl_code "${url}")"
    record "${url}" "${url}" "${code}"
  fi
  if [[ "${local80}" -eq 1 ]]; then
    code="$(curl_code "http://${DOMAIN}/" --resolve "${DOMAIN}:80:127.0.0.1")"
    record "http://${DOMAIN}/ (local :80)" "http://${DOMAIN}/" "${code}" --resolve "${DOMAIN}:80:127.0.0.1"
  fi
  if [[ "${local443}" -eq 1 ]]; then
    code="$(curl_code "https://${DOMAIN}/" --resolve "${DOMAIN}:443:127.0.0.1")"
    record "https://${DOMAIN}/ (local :443)" "https://${DOMAIN}/" "${code}" --resolve "${DOMAIN}:443:127.0.0.1"
  fi

  if [[ -n "${ok_url}" ]]; then
    local css notfound base
    base="${ok_url%/}"
    css="$(curl_code "${base}/assets/style.css" "${ok_extra[@]}")"
    notfound="$(curl_code "${base}/nope" "${ok_extra[@]}")"
    log "  ${base}/assets/style.css -> ${css}"
    log "  ${base}/nope -> ${notfound} (expect 404)"
    VERIFY_LINES+=("${base}/assets/style.css -> ${css}")
    VERIFY_LINES+=("${base}/nope -> ${notfound}")
  else
    warn "no URL returned HTTP 200 yet; if this is a new DNS record or the proxy still needs a manual step, that is expected"
  fi
}

# ---------------------------------------------------------------------------
# Uninstall
# ---------------------------------------------------------------------------

load_state_for_uninstall() {
  local file=""
  if [[ -f "${STATE_FILE_DOMAIN}" ]]; then
    file="${STATE_FILE_DOMAIN}"
  elif [[ -f "${STATE_FILE}" ]]; then
    file="${STATE_FILE}"
  fi
  if [[ -n "${file}" ]]; then
    log "reading state from ${file}"
    # Parse without sourcing, to stay strict.
    local line key value
    while IFS= read -r line || [[ -n "${line}" ]]; do
      [[ "${line}" == *=* ]] || continue
      key="${line%%=*}"
      value="${line#*=}"
      case "${key}" in
        root) SITE_ROOT="${value}" ;;
        proxy) CHOSEN_PROXY="${value}" ;;
        config_path) CONFIG_PATH="${value}" ;;
        config_link) CONFIG_LINK="${value}" ;;
        compose_dir) COMPOSE_DIR="${value}" ;;
        publish_port) PUBLISH_PORT="${value}" ;;
      esac
    done < "${file}"
  else
    warn "no state file found; uninstall will use the arguments you passed"
    if [[ "${PROXY}" != "auto" ]]; then
      CHOSEN_PROXY="${PROXY}"
    fi
  fi
}

uninstall_site() {
  info "uninstalling the Dewtype site for ${DOMAIN}"
  load_state_for_uninstall

  if [[ -n "${CONFIG_PATH}" && -f "${CONFIG_PATH}" ]]; then
    if grep -q "${DOMAIN}\|dewtype-site" "${CONFIG_PATH}" 2>/dev/null; then
      backup_file "${CONFIG_PATH}"
      run_root rm -f "${CONFIG_PATH}"
      log "removed ${CONFIG_PATH}"
    else
      warn "refusing to delete ${CONFIG_PATH} (it does not mention ${DOMAIN} or dewtype-site)"
    fi
  fi
  if [[ -n "${CONFIG_LINK}" && -L "${CONFIG_LINK}" ]]; then
    run_root rm -f "${CONFIG_LINK}"
    log "removed symlink ${CONFIG_LINK}"
  fi

  if [[ "${CHOSEN_PROXY}" == "nginx-container" || -f "${COMPOSE_DIR}/docker-compose.yml" ]]; then
    if have_cmd docker && [[ -f "${COMPOSE_DIR}/docker-compose.yml" ]]; then
      if is_dry; then
        printf 'dry-run: docker compose -f %s down\n' "${COMPOSE_DIR}/docker-compose.yml"
      else
        maybe_sudo docker compose -f "${COMPOSE_DIR}/docker-compose.yml" down || true
      fi
    fi
    if [[ -d "${COMPOSE_DIR}" ]]; then
      run_root rm -f "${COMPOSE_DIR}/docker-compose.yml" "${COMPOSE_DIR}/nginx-container.default.conf"
      # Remove the compose dir only if it is now empty.
      if is_dry; then
        printf 'dry-run: rmdir %s if empty\n' "${COMPOSE_DIR}"
      else
        maybe_sudo rmdir "${COMPOSE_DIR}" 2>/dev/null || true
      fi
    fi
  fi

  # Reload the host proxy after removing our snippet, if we can.
  if ! is_dry; then
    if have_cmd caddy && [[ "${CHOSEN_PROXY}" == "caddy" ]]; then
      local cf
      cf="$(find_caddyfile || true)"
      if [[ -n "${cf}" ]]; then
        if maybe_sudo caddy validate --config "${cf}"; then
          if pgrep -x caddy >/dev/null 2>&1 || { have_cmd systemctl && systemctl is-active --quiet caddy 2>/dev/null; }; then
            maybe_sudo caddy reload --config "${cf}" || warn "caddy reload after uninstall failed"
          fi
        else
          warn "caddy validate after uninstall failed"
        fi
      fi
    elif have_cmd nginx && [[ "${CHOSEN_PROXY}" == "nginx" ]]; then
      maybe_sudo nginx -t && maybe_sudo systemctl reload nginx 2>/dev/null || maybe_sudo nginx -s reload 2>/dev/null || warn "nginx reload after uninstall failed"
    fi
  else
    printf 'dry-run: validate and reload the proxy after removing this site, if it is host caddy or nginx\n'
  fi

  if [[ -d "${SITE_ROOT}" ]]; then
    local stamp
    stamp="$(date +%Y%m%d-%H%M%S)"
    if is_dry; then
      printf 'dry-run: backup %s then rm -rf %s\n' "${SITE_ROOT}" "${SITE_ROOT}"
    else
      maybe_sudo mkdir -p "${BACKUP_BASE}/${stamp}/site"
      maybe_sudo rsync -a "${SITE_ROOT}/" "${BACKUP_BASE}/${stamp}/site/"
      maybe_sudo rm -rf "${SITE_ROOT}"
      log "removed ${SITE_ROOT} (backup at ${BACKUP_BASE}/${stamp}/site/)"
    fi
  fi

  if [[ -f "${STATE_FILE_DOMAIN}" ]]; then
    run_root rm -f "${STATE_FILE_DOMAIN}"
  fi
  if [[ -f "${STATE_FILE}" ]] && grep -q "domain=${DOMAIN}" "${STATE_FILE}" 2>/dev/null; then
    run_root rm -f "${STATE_FILE}"
  fi
  ok "uninstall planned or complete for ${DOMAIN}"
}

# ---------------------------------------------------------------------------
# Summary
# ---------------------------------------------------------------------------

print_summary() {
  cat <<EOF

SUMMARY
-------
mode:          ${MODE}
action:        ${ACTION}
domain:        ${DOMAIN}
web root:      ${SITE_ROOT}
source:        ${SITE_SRC}
detected:      ${DETECTED_INGRESS} (${DETECTED_DETAIL})
proxy used:    ${CHOSEN_PROXY}
config file:   ${CONFIG_PATH:-none}
config link:   ${CONFIG_LINK:-none}
compose dir:   ${COMPOSE_DIR}
DNS:           ${DNS_NOTE:-not checked}${DNS_IPS:+ (${DNS_IPS})}
certificates:  ${CERT_STATUS}
EOF
  if [[ ${#VERIFY_LINES[@]} -gt 0 ]]; then
    log "verify:"
    local line
    for line in "${VERIFY_LINES[@]}"; do
      log "  ${line}"
    done
  fi
  if is_dry; then
    log ""
    log "This was a dry run. Re-run with --apply to make changes."
    log "  sudo ${SCRIPT_DIR}/deploy.sh --domain ${DOMAIN} --root ${SITE_ROOT} --proxy ${PROXY} --apply"
  fi
  if [[ "${MANUAL_REQUIRED}" -eq 1 && "${ACTION}" != "uninstall" ]]; then
    log ""
    log "A manual proxy step is still required (see above)."
  fi
}

# ---------------------------------------------------------------------------
# Main
# ---------------------------------------------------------------------------

check_prereqs
detect_ingress

if [[ "${ACTION}" == "uninstall" ]]; then
  uninstall_site
  print_summary
  exit 0
fi

choose_proxy
check_dns
sync_files

if [[ "${ACTION}" == "update" ]]; then
  info "update mode: site files only, proxy config left unchanged"
  verify_site
  print_summary
  exit 0
fi

case "${CHOSEN_PROXY}" in
  caddy)
    configure_caddy
    ;;
  nginx)
    configure_nginx
    ;;
  nginx-container)
    configure_nginx_container
    ;;
  manual)
    print_manual_steps
    ;;
  *)
    die "internal error: unknown proxy '${CHOSEN_PROXY}'"
    ;;
esac

# If we wrote a Caddy snippet that still needs an import, print that too.
if [[ "${CHOSEN_PROXY}" == "caddy" && "${MANUAL_REQUIRED}" -eq 1 ]]; then
  print_manual_steps
fi

write_state
verify_site
print_summary

if [[ "${MANUAL_REQUIRED}" -eq 1 ]]; then
  exit 2
fi
exit 0
