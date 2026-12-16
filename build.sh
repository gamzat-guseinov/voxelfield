#!/usr/bin/env bash
# Voxelfield: отправляет проект на GitHub, собирает APK в GitHub Actions
# и кладёт готовый файл в папку ./apk
#
# Нужны: git, curl, python3, unzip.
# Репозиторий создаётся публичным (код проекта будет виден всем). Ввод токена на экране виден.
# Токен: GitHub -> Settings -> Developer settings -> Personal access tokens (classic),
# права "repo" и "workflow". Токен не печатается, не пишется в файлы и в .git/config.
set -uo pipefail

REPO_NAME="${REPO_NAME:-voxelfield}"
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
OUT="$HERE/apk"
API="https://api.github.com"

for c in git curl python3 unzip; do
  command -v "$c" >/dev/null || { echo "Не найдена программа: $c"; exit 1; }
done

read -r -p "GitHub username: " GH_USER
read -r -p "GitHub token: " GH_TOKEN
[ -n "$GH_USER" ] && [ -n "$GH_TOKEN" ] || { echo "Нужны и username, и token."; exit 1; }

TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"; unset GH_TOKEN' EXIT
umask 077
# заголовок авторизации лежит во временном файле, а не в списке процессов
printf 'Authorization: Bearer %s\n' "$GH_TOKEN" > "$TMP/hdr"
printf 'Accept: application/vnd.github+json\n' >> "$TMP/hdr"

gh() { curl -sS -H @"$TMP/hdr" "$@"; }
jget() { python3 -I -c 'import sys,json
try:
    d=json.load(sys.stdin)
    for k in sys.argv[1].split("."):
        d=d[int(k)] if k.isdigit() else d[k]
    print(d if d is not None else "")
except Exception:
    print("")' "$1"; }

echo "Проверяю токен..."
LOGIN="$(gh "$API/user" | jget login)"
[ -n "$LOGIN" ] || { echo "Токен не подошёл (проверьте токен и права repo, workflow)."; exit 1; }
[ "${LOGIN,,}" = "${GH_USER,,}" ] || echo "Внимание: токен принадлежит $LOGIN, использую это имя."
OWNER="$LOGIN"

CODE="$(gh -o /dev/null -w '%{http_code}' "$API/repos/$OWNER/$REPO_NAME")"
if [ "$CODE" = "404" ]; then
  echo "Создаю публичный репозиторий $OWNER/$REPO_NAME..."
  gh -X POST "$API/user/repos" -d "{\"name\":\"$REPO_NAME\",\"private\":false}" -o /dev/null
elif [ "$CODE" != "200" ]; then
  echo "Не удалось обратиться к репозиторию (HTTP $CODE)."; exit 1
fi

echo "Готовлю копию проекта..."
SRC="$TMP/src"; mkdir -p "$SRC"
( cd "$HERE" && tar --exclude=./apk --exclude=./out --exclude=./_apkbuild --exclude=./.git \
    --exclude=./voxelfield --exclude=./voxelfield.exe --exclude=./game -cf - . ) | ( cd "$SRC" && tar -xf - )
cd "$SRC"
git init -q -b main
git add -A
git -c user.name="Voxelfield build" -c user.email="build@localhost" commit -q -m "Voxelfield build $(date +%F_%T)"
SHA="$(git rev-parse HEAD)"

echo "Отправляю на GitHub..."
AUTH="$(printf '%s:%s' "$OWNER" "$GH_TOKEN" | base64 | tr -d '\n')"
export GIT_CONFIG_COUNT=1 GIT_CONFIG_KEY_0=http.extraheader GIT_CONFIG_VALUE_0="AUTHORIZATION: basic $AUTH"
git push -q --force "https://github.com/$OWNER/$REPO_NAME.git" main || { echo "Push не удался."; exit 1; }
unset GIT_CONFIG_COUNT GIT_CONFIG_KEY_0 GIT_CONFIG_VALUE_0 AUTH

echo "Жду запуск сборки..."
RUN=""
for _ in $(seq 1 40); do
  RUN="$(gh "$API/repos/$OWNER/$REPO_NAME/actions/runs?head_sha=$SHA" | jget workflow_runs.0.id)"
  [ -n "$RUN" ] && break
  sleep 5
done
[ -n "$RUN" ] || { echo "Сборка не запустилась. Проверьте вкладку Actions в репозитории (нужно право workflow)."; exit 1; }
echo "Сборка: https://github.com/$OWNER/$REPO_NAME/actions/runs/$RUN"

STATUS=""; CONCL=""
for i in $(seq 1 360); do
  J="$(gh "$API/repos/$OWNER/$REPO_NAME/actions/runs/$RUN")"
  STATUS="$(printf '%s' "$J" | jget status)"; CONCL="$(printf '%s' "$J" | jget conclusion)"
  [ "$STATUS" = "completed" ] && break
  printf '\r  %s (%d мин)   ' "$STATUS" $((i/6)); sleep 10
done
echo

mkdir -p "$OUT"
if [ "$CONCL" != "success" ]; then
  echo "Сборка завершилась с результатом: ${CONCL:-неизвестно}"
  gh -L "$API/repos/$OWNER/$REPO_NAME/actions/runs/$RUN/logs" -o "$OUT/build_log.zip"
  if unzip -tq "$OUT/build_log.zip" >/dev/null 2>&1; then
    ( cd "$OUT" && rm -rf build_log && mkdir build_log && unzip -q build_log.zip -d build_log \
      && cat build_log/*Build*.txt build_log/*/*Build*.txt 2>/dev/null > build_log.txt; tail -n 40 build_log.txt )
    echo "Полный лог: $OUT/build_log.txt"
  fi
  exit 1
fi

echo "Скачиваю APK..."
ART_URL="$(gh "$API/repos/$OWNER/$REPO_NAME/actions/runs/$RUN/artifacts" | jget artifacts.0.archive_download_url)"
[ -n "$ART_URL" ] || { echo "Артефакт не найден."; exit 1; }
gh -L "$ART_URL" -o "$TMP/art.zip"
unzip -qo "$TMP/art.zip" -d "$OUT" || { echo "Не удалось распаковать артефакт."; exit 1; }
echo "Готово: $OUT/voxelfield.apk"
echo "Установка: скопируйте файл на телефон и откройте его (разрешите установку из неизвестных источников)."
