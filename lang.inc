/* ============ пиксельный шрифт 5x7: латиница и кириллица, перевод строк (весь текст и цифры - чёрные) ============
 * Весь текст в коде написан по-английски. text() сам переводит его на русский через tr(),
 * поэтому новая надпись появляется на двух языках, если добавить пару в таблицу TR ниже. */
#define TEXT_COLOR 0x000000
static const char FCH[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789:-/.!+,?()%>=_";
static const uint8_t FG[][7] = {
{0x0E,0x11,0x11,0x1F,0x11,0x11,0x11},{0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E},{0x0E,0x11,0x10,0x10,0x10,0x11,0x0E},
{0x1E,0x11,0x11,0x11,0x11,0x11,0x1E},{0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F},{0x1F,0x10,0x10,0x1E,0x10,0x10,0x10},
{0x0E,0x11,0x10,0x17,0x11,0x11,0x0F},{0x11,0x11,0x11,0x1F,0x11,0x11,0x11},{0x0E,0x04,0x04,0x04,0x04,0x04,0x0E},
{0x07,0x02,0x02,0x02,0x02,0x12,0x0C},{0x11,0x12,0x14,0x18,0x14,0x12,0x11},{0x10,0x10,0x10,0x10,0x10,0x10,0x1F},
{0x11,0x1B,0x15,0x15,0x11,0x11,0x11},{0x11,0x19,0x15,0x13,0x11,0x11,0x11},{0x0E,0x11,0x11,0x11,0x11,0x11,0x0E},
{0x1E,0x11,0x11,0x1E,0x10,0x10,0x10},{0x0E,0x11,0x11,0x11,0x15,0x12,0x0D},{0x1E,0x11,0x11,0x1E,0x14,0x12,0x11},
{0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E},{0x1F,0x04,0x04,0x04,0x04,0x04,0x04},{0x11,0x11,0x11,0x11,0x11,0x11,0x0E},
{0x11,0x11,0x11,0x11,0x11,0x0A,0x04},{0x11,0x11,0x11,0x15,0x15,0x15,0x0A},{0x11,0x11,0x0A,0x04,0x0A,0x11,0x11},
{0x11,0x11,0x0A,0x04,0x04,0x04,0x04},{0x1F,0x01,0x02,0x04,0x08,0x10,0x1F},
{0x0E,0x11,0x13,0x15,0x19,0x11,0x0E},{0x04,0x0C,0x04,0x04,0x04,0x04,0x0E},{0x0E,0x11,0x01,0x02,0x04,0x08,0x1F},
{0x1F,0x02,0x04,0x02,0x01,0x11,0x0E},{0x02,0x06,0x0A,0x12,0x1F,0x02,0x02},{0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E},
{0x06,0x08,0x10,0x1E,0x11,0x11,0x0E},{0x1F,0x01,0x02,0x04,0x08,0x08,0x08},{0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E},
{0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C},
{0,0x04,0,0,0,0x04,0},{0,0,0,0x1F,0,0,0},{0x01,0x01,0x02,0x04,0x08,0x10,0x10},{0,0,0,0,0,0x0C,0x0C},
{0x04,0x04,0x04,0x04,0x04,0,0x04},{0,0x04,0x04,0x1F,0x04,0x04,0},
{0,0,0,0,0x0C,0x04,0x08},{0x0E,0x11,0x01,0x02,0x04,0,0x04},{0x02,0x04,0x08,0x08,0x08,0x04,0x02},{0x08,0x04,0x02,0x02,0x02,0x04,0x08},
{0x19,0x19,0x02,0x04,0x08,0x13,0x13},{0x08,0x04,0x02,0x01,0x02,0x04,0x08},{0,0,0x1F,0,0x1F,0,0},{0,0,0,0,0,0,0x1F}
};
/* кириллица: А Б В Г Д Е Ж З И Й К Л М Н О П Р С Т У Ф Х Ц Ч Ш Щ Ъ Ы Ь Э Ю Я Ё */
static const uint8_t FGC[33][7] = {
{0x0E,0x11,0x11,0x1F,0x11,0x11,0x11},{0x1F,0x10,0x10,0x1E,0x11,0x11,0x1E},{0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E},{0x1F,0x10,0x10,0x10,0x10,0x10,0x10},
{0x0F,0x09,0x09,0x09,0x09,0x1F,0x11},{0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F},{0x15,0x15,0x15,0x0E,0x15,0x15,0x15},{0x0E,0x11,0x01,0x06,0x01,0x11,0x0E},
{0x11,0x11,0x13,0x15,0x19,0x11,0x11},{0x0A,0x11,0x13,0x15,0x19,0x11,0x11},{0x11,0x12,0x14,0x18,0x14,0x12,0x11},{0x07,0x09,0x09,0x09,0x09,0x09,0x19},
{0x11,0x1B,0x15,0x15,0x11,0x11,0x11},{0x11,0x11,0x11,0x1F,0x11,0x11,0x11},{0x0E,0x11,0x11,0x11,0x11,0x11,0x0E},{0x1F,0x11,0x11,0x11,0x11,0x11,0x11},
{0x1E,0x11,0x11,0x1E,0x10,0x10,0x10},{0x0E,0x11,0x10,0x10,0x10,0x11,0x0E},{0x1F,0x04,0x04,0x04,0x04,0x04,0x04},{0x11,0x11,0x11,0x0F,0x01,0x11,0x0E},
{0x04,0x0E,0x15,0x15,0x15,0x0E,0x04},{0x11,0x11,0x0A,0x04,0x0A,0x11,0x11},{0x11,0x11,0x11,0x11,0x11,0x1F,0x01},{0x11,0x11,0x11,0x0F,0x01,0x01,0x01},
{0x15,0x15,0x15,0x15,0x15,0x15,0x1F},{0x15,0x15,0x15,0x15,0x15,0x1F,0x01},{0x18,0x08,0x08,0x0E,0x09,0x09,0x0E},{0x11,0x11,0x11,0x19,0x15,0x15,0x19},
{0x10,0x10,0x10,0x1E,0x11,0x11,0x1E},{0x0E,0x11,0x01,0x07,0x01,0x11,0x0E},{0x12,0x15,0x15,0x1D,0x15,0x15,0x12},{0x0F,0x11,0x11,0x0F,0x05,0x09,0x11},
{0x0A,0x1F,0x10,0x1E,0x10,0x10,0x1F}
};
static float cell_of(float sc) { return fmaxf(1, floorf(sc * g_ui_px + 0.5f)) / g_ui_px; }

/* ---- перевод ---- */
typedef struct { const char *en, *ru; } Tr2;
static const Tr2 TR[] = {
/* меню */
{"PLAY","ИГРАТЬ"},{"SETTINGS","НАСТРОЙКИ"},{"QUIT","ВЫХОД"},{"BACK","НАЗАД"},{"START","НАЧАТЬ"},{"NEW MATCH","НОВЫЙ МАТЧ"},{"PAUSE","ПАУЗА"},
{"RESUME","ПРОДОЛЖИТЬ"},{"MAIN MENU","ГЛАВНОЕ МЕНЮ"},{"MODE","РЕЖИМ"},{"MAP","КАРТА"},{"BOTS","БОТЫ"},
{"TEAM SIZE","РАЗМЕР КОМАНД"},{"MATCH LENGTH","ДЛИНА МАТЧА"},{"GRAVITY","ГРАВИТАЦИЯ"},{"SELF DAMAGE","УРОН СЕБЕ"},{"SELECT MAP","ВЫБОР КАРТЫ"},
{"SMALL MAPS","МАЛЕНЬКИЕ КАРТЫ"},{"LARGE MAPS","БОЛЬШИЕ КАРТЫ"},{"MAP: ","КАРТА: "},{"LOADING","ЗАГРУЗКА"},
{"MOUSE SPEED","ЧУВСТВИТЕЛЬНОСТЬ"},{"INVERT MOUSE","ИНВЕРСИЯ ВЗГЛЯДА"},{"VOLUME","ГРОМКОСТЬ"},{"MUSIC","МУЗЫКА"},{"FIELD OF VIEW","УГОЛ ОБЗОРА"},
{"FLY KEY F","ПОЛЁТ НА F"},{"SHOW FPS","ПОКАЗАТЬ FPS"},{"CHEAT MENU","МЕНЮ ЧИТОВ"},{"GRAPHICS","ГРАФИКА"},{"LANGUAGE","ЯЗЫК"},
{"PIXEL SIZE","РАЗМЕР ПИКСЕЛЯ"},{"SHADERS","ШЕЙДЕРЫ"},{"BLOOM","СВЕЧЕНИЕ"},{"DYNAMIC LIGHT","ДИНАМИЧЕСКИЙ СВЕТ"},{"SUN RAYS","ЛУЧИ СОЛНЦА"},
{"BODYCAM LENS","ЛИНЗА БОДИКАМ"},{"FILM GRAIN","ЗЕРНО ПЛЁНКИ"},{"MOTION BLUR","РАЗМЫТИЕ ДВИЖЕНИЯ"},{"RETRO COLORS","РЕТРО ЦВЕТА"},
{"CAMERA MOTION","ТРЯСКА КАМЕРЫ"},{"SHADOWS","ТЕНИ"},{"REFLECTIONS","ОТРАЖЕНИЯ"},{"CHEATS (F1)","ЧИТЫ (F1)"},{"CHEATS","ЧИТЫ"},
{"FLIGHT","ПОЛЁТ"},{"INFINITE AMMO","БЕСКОНЕЧНЫЕ ПАТРОНЫ"},{"BOT BRAINS ","УМ БОТОВ "},{"BOT PLAYS FOR ME: ON","БОТ ИГРАЕТ ЗА МЕНЯ: ДА"},
{"BOT PLAYS FOR ME: OFF","БОТ ИГРАЕТ ЗА МЕНЯ: НЕТ"},{"CLOSE (F1)","ЗАКРЫТЬ (F1)"},
{"ON","ВКЛ"},{"OFF","ВЫКЛ"},{"LOW","НИЗКАЯ"},{"NORMAL","ОБЫЧНЫЙ"},{"STRONG","СИЛЬНАЯ"},{"AUTO","АВТО"},{"SHORT","КОРОТКИЙ"},{"LONG","ДОЛГИЙ"},{"ENDLESS","БЕСКОНЕЧНЫЙ"},
/* режимы, сложность */
{"1 VS 1","1 НА 1"},{"2 VS 2","2 НА 2"},{"10 VS 10","10 НА 10"},{"ZOMBIES","ЗОМБИ"},{"CAPTURE FLAG","ЗАХВАТ ФЛАГА"},{"CAPTURE POINTS","ЗАХВАТ ТОЧЕК"},
{"DUEL ONE ON ONE","ДУЭЛЬ ОДИН НА ОДИН"},{"TWO ON TWO TEAM MATCH","КОМАНДНЫЙ МАТЧ 2 НА 2"},{"TEN ON TEN TEAM MATCH","КОМАНДНЫЙ МАТЧ 10 НА 10"},
{"SURVIVE ZOMBIE WAVES WITH 3 ALLIES","ВЫЖИВАЙ В ВОЛНАХ ЗОМБИ С 3 СОЮЗНИКАМИ"},{"TAKE THE ENEMY FLAG AND BRING IT HOME","УКРАДИ ФЛАГ ВРАГА И ПРИНЕСИ ДОМОЙ"},
{"HOLD POINTS A B C TO SCORE","ДЕРЖИ ТОЧКИ A B C ДЛЯ ОЧКОВ"},
{"ROOKIE","НОВИЧОК"},{"EASY","ЛЁГКИЙ"},{"HARD","СЛОЖНЫЙ"},{"NIGHTMARE","КОШМАР"},
/* карты */
{"SANDSTORM","ПЕСЧАНАЯ БУРЯ"},{"SUBURBIA","ПРИГОРОД"},{"TWIN FORTS","КРЕПОСТИ-БЛИЗНЕЦЫ"},{"DOCKYARD","ПОРТ"},{"BUILD SITE","СТРОЙКА"},
{"ICEPOST","ЛЕДОВЫЙ ПОСТ"},{"JUNGLE","ДЖУНГЛИ"},{"CAVERN","ПЕЩЕРА"},{"TEMPLE","ХРАМ"},
{"DESERT TOWN: THREE LANES - TUNNEL - ROOF AND ARCHED MIDDLE","ПУСТЫННЫЙ ГОРОД: ТРИ УЛИЦЫ - ТУННЕЛЬ - КРЫШИ И АРКИ"},
{"SMALL YARDS: TWO HOUSES WITH SECOND FLOOR AND A STREET","ДВОРЫ: ДВА ДОМА С ВТОРЫМ ЭТАЖОМ И УЛИЦА"},
{"TWO FORTS OVER A RIVER WITH A COVERED BRIDGE","ДВЕ КРЕПОСТИ НАД РЕКОЙ И КРЫТЫЙ МОСТ"},
{"CONTAINER YARD: TIGHT CORNERS AND A CENTRAL CATWALK","КОНТЕЙНЕРЫ: ТЕСНЫЕ УГЛЫ И ЦЕНТРАЛЬНЫЙ МОСТИК"},
{"SNOW VILLAGE: CABINS - PINES AND A WATCHTOWER","СНЕЖНАЯ ДЕРЕВНЯ: ДОМИКИ - СОСНЫ И ВЫШКА"},
{"THREE FLOORS: TREE HOUSES - ROPE BRIDGES AND A RIVER","ТРИ ЯРУСА: ДОМА НА ДЕРЕВЬЯХ - МОСТЫ И РЕКА"},
{"DEEP CAVE: HANGING PATHS OVER AN UNDERGROUND LAKE","ГЛУБОКАЯ ПЕЩЕРА: ТРОПЫ НАД ПОДЗЕМНЫМ ОЗЕРОМ"},
{"SUNKEN TEMPLE: PYRAMID TIERS - MOAT AND AQUEDUCTS","ХРАМ: ПИРАМИДА - РОВ И АКВЕДУКИ"},
{"HUGE DESERT TOWN: ALLEYS - TUNNELS - ROOFTOP BRIDGES","БОЛЬШОЙ ГОРОД: ПЕРЕУЛКИ - ТУННЕЛИ - МОСТЫ НА КРЫШАХ"},
{"SUBURB: HOUSES - DINER - GAS STATION AND WATER TOWER","ПРИГОРОД: ДОМА - КАФЕ - ЗАПРАВКА И БАШНЯ"},
{"TWO CASTLES - VILLAGE - WATERMILL AND THREE BRIDGES","ДВА ЗАМКА - ДЕРЕВНЯ - МЕЛЬНИЦА И ТРИ МОСТА"},
{"CONSTRUCTION: TOWER CRANES - PIT - CONCRETE FRAMES","СТРОЙКА: КРАНЫ - КОТЛОВАН - БЕТОННЫЕ КАРКАСЫ"},
{"BIG SNOW VILLAGE: CHURCH - TAVERN - SAWMILL - POND","БОЛЬШАЯ ДЕРЕВНЯ: ЦЕРКОВЬ - ТАВЕРНА - ЛЕСОПИЛКА"},
{"GIANT TREES - TREE VILLAGE - RIVER AND RUINS","ГИГАНТСКИЕ ДЕРЕВЬЯ - ДЕРЕВНЯ - РЕКА И РУИНЫ"},
{"UNDERGROUND MINE: LAKE - PILLARS AND HANGING PATHS","ШАХТА: ОЗЕРО - КОЛОННЫ И ПОДВЕСНЫЕ ТРОПЫ"},
{"LOST CITY: PYRAMID - MOAT - COLONNADES AND AQUEDUCT","ЗАТЕРЯННЫЙ ГОРОД: ПИРАМИДА - РОВ - КОЛОННАДЫ"},
/* оружие */
{"PISTOL","ПИСТОЛЕТ"},{"SMG","ПИСТОЛЕТ-ПУЛЕМЁТ"},{"RIFLE","ВИНТОВКА"},{"SHOTGUN","ДРОБОВИК"},{"DOUBLE BARREL","ДВУСТВОЛКА"},{"SNIPER","СНАЙПЕРКА"},
{"MINIGUN","МИНИГАН"},{"ROCKET LAUNCHER","РАКЕТНИЦА"},{"GRENADE LAUNCHER","ГРАНАТОМЁТ"},{"MAGNUM","МАГНУМ"},{"DUAL PISTOLS","ДВА ПИСТОЛЕТА"},
{"SILENCED PISTOL","ПИСТОЛЕТ С ГЛУШИТЕЛЕМ"},{"DESERT EAGLE","ДЕЗЕРТ ИГЛ"},{"PDW","ПДВ"},{"MACHINE GUN","ПУЛЕМЁТ"},{"NAILGUN","ГВОЗДОМЁТ"},
{"RPG","РПГ"},{"CROSSBOW","АРБАЛЕТ"},{"FRAG","ОСКОЛОЧНАЯ"},{"SMOKE","ДЫМОВАЯ"},{"STUN","ГЛУШИЛКА"},
{"LOADOUT","СНАРЯЖЕНИЕ"},{"PRIMARY","ОСНОВНОЕ"},{"EXPLOSIVE","ВЗРЫВНОЕ"},{"GRENADE","ГРАНАТА"},{"DEPLOY","В БОЙ"},{"AUTO SPAWN","АВТО ПОЯВЛЕНИЕ"},
{"DAMAGE ","УРОН "},{"MAGAZINE ","ОБОЙМА "},{"RATE ","ТЕМП "},{" PER MIN"," В МИН"},{"PIERCES THROUGH","ПРОБИВАЕТ НАСКВОЗЬ"},{"ACID CLOUD","КИСЛОТНОЕ ОБЛАКО"},
{"QUIET","ТИХИЙ"},{"BLAST AND SHRAPNEL","ВЗРЫВ И ОСКОЛКИ"},{"BLOCKS THE VIEW","ЗАКРЫВАЕТ ОБЗОР"},{"BLINDS AND DEAFENS","ОСЛЕПЛЯЕТ И ГЛУШИТ"},
/* бой */
{"YOU DIED","ВЫ ПОГИБЛИ"},{"MUTED","ЗВУК ВЫКЛ"},{"You","Вы"},{"Zombie","Зомби"},{"RED TEAM WINS!","КРАСНЫЕ ПОБЕДИЛИ!"},{"BLUE TEAM WINS!","СИНИЕ ПОБЕДИЛИ!"},
{"RED TEAM WINS","КРАСНЫЕ ПОБЕДИЛИ"},{"BLUE TEAM WINS","СИНИЕ ПОБЕДИЛИ"},{"RED","КРАСНЫЕ"},{"BLUE","СИНИЕ"},{"HOME","ДОМА"},{"TAKEN","ВЗЯТ"},{"DROPPED","УРОНЕН"},
{"CAPTURED","ЗАХВАЧЕН"},{"RETURNED","ВОЗВРАЩЁН"},{"RETURN YOUR FLAG FIRST!","СНАЧАЛА ВЕРНИТЕ СВОЙ ФЛАГ!"},{"YOU HAVE THE FLAG - RUN HOME!","ФЛАГ У ВАС - БЕГИТЕ ДОМОЙ!"},
{"WAVE ","ВОЛНА "},{"NEXT WAVE IN ","СЛЕДУЮЩАЯ ВОЛНА ЧЕРЕЗ "},{"ZOMBIES ","ЗОМБИ "},{"KILLS ","УБИЙСТВ "},{"CAPTURING ","ЗАХВАТ "},{"POINT ","ТОЧКА "},
{"BLUE     KILLS DEATHS","СИНИЕ    УБИЙ СМЕРТИ"},{"RED      KILLS DEATHS","КРАСНЫЕ  УБИЙ СМЕРТИ"},
{"WASD MOVE  SHIFT RUN  SPACE JUMP  C CROUCH  F FLY","WASD ХОД  SHIFT БЕГ  ПРОБЕЛ ПРЫЖОК  C ПРИСЕСТ  F ПОЛЁТ"},
{"LMB FIRE  RMB ZOOM  R RELOAD  G GRENADE  1-3 WEAPONS","ЛКМ ОГОНЬ  ПКМ ПРИЦЕЛ  R ПЕРЕЗАРЯДКА  G ГРАНАТА  1-3 ОРУЖИЕ"},
{"TAB SCORES  ESC PAUSE  M MUTE","TAB СЧЁТ  ESC ПАУЗА  M ЗВУК"},
/* сеть и сенсор */
{"LAN GAME","СЕТЕВАЯ ИГРА"},{"HOST GAME","СОЗДАТЬ ИГРУ"},{"STOP HOSTING","ЗАКРЫТЬ ИГРУ"},{"GAMES ON THE NETWORK","ИГРЫ В СЕТИ"},{"SEARCHING...","ПОИСК..."},
{"JOIN BY IP","ПОДКЛЮЧИТЬСЯ ПО IP"},{"JOIN","ВОЙТИ"},{"CLEAR","СТЕРЕТЬ"},{"PLAYERS ","ИГРОКОВ "},{"HOSTING: WAITING FOR PLAYERS","ИГРА СОЗДАНА: ЖДЁМ ИГРОКОВ"},
{"CONNECTING...","ПОДКЛЮЧЕНИЕ..."},{"CONNECTION LOST","СОЕДИНЕНИЕ ПОТЕРЯНО"},{"HOST LEFT","ХОЗЯИН ВЫШЕЛ"},{"HOST IS FULL","ИГРА ЗАПОЛНЕНА"},{"PLAYER ","ИГРОК "},
{"TOUCH CONTROLS","СЕНСОРНОЕ УПРАВЛЕНИЕ"},{"EDIT BUTTONS","ПЕРЕСТАВИТЬ КНОПКИ"},{"DONE","ГОТОВО"},{"RESET","СБРОС"},{"SIZE ","РАЗМЕР "},{"OPACITY ","ПРОЗРАЧНОСТЬ "},
{"DRAG A BUTTON TO MOVE IT","ПЕРЕТАЩИТЕ КНОПКУ, ЧТОБЫ ПЕРЕМЕСТИТЬ"},{"TAP A BUTTON TO SELECT IT","КОСНИТЕСЬ КНОПКИ, ЧТОБЫ ВЫБРАТЬ"},
{"STICK","СТИК"},{"FIRE","ОГОНЬ"},{"AIM","ПРИЦЕЛ"},{"JUMP","ПРЫЖОК"},{"CROUCH","ПРИСЕСТЬ"},{"RELOAD","ПЕРЕЗАР."},{"GREN","ГРАН."},{"RUN","БЕГ"},{"MENU","МЕНЮ"},
{"LEFT","ВЫШЕЛ"},{"ADMIN","АДМИН"},{"KICK","КИК"},{"CHEATS: ON","ЧИТЫ: ВКЛ"},{"CHEATS: OFF","ЧИТЫ: ВЫКЛ"},{"PLAYER 0 (YOU)","ИГРОК 0 (ВЫ)"},{"KICKED BY HOST","ХОСТ ВАС ВЫГНАЛ"},{"JOINED","ЗАШЁЛ"},{"NO ANSWER","НЕТ ОТВЕТА"},{"CANNOT OPEN THE NETWORK PORT","НЕ УДАЛОСЬ ОТКРЫТЬ ПОРТ"},{"SCORES","СЧЁТ"},{"NO BUTTON","НЕТ КНОПКИ"},{"LOOK SPEED","СКОРОСТЬ ВЗГЛЯДА"},
};
#define TR_N ((int)(sizeof TR / sizeof TR[0]))
static int g_lang_ru = 1;
static size_t tr_words(const char *s, char *o, size_t n) {
    const char *p = s;
    while (*p && n < 240) {
        const char *e = p; while (*e && *e != ' ') e++;
        char w[40]; size_t wl = (size_t)(e - p); if (wl > 39) wl = 39; memcpy(w, p, wl); w[wl] = 0;
        const char *r = w;
        for (int i = 0; i < TR_N; i++) if (!strcmp(w, TR[i].en)) { r = TR[i].ru; break; }
        size_t rl = strlen(r); if (n + rl > 240) break;
        memcpy(o + n, r, rl); n += rl;
        if (*e == ' ') o[n++] = ' ';
        p = *e ? e + 1 : e;
    }
    o[n] = 0; return n;
}
static const char *tr(const char *s) {
    if (!g_lang_ru || !s[0]) return s;
    static char buf[8][256]; static int bi;
    char *o = buf[bi = (bi + 1) & 7];
    for (int i = 0; i < TR_N; i++) if (!strcmp(s, TR[i].en)) return TR[i].ru;
    int best = -1; size_t bl = 0;                          /* общее начало: "DAMAGE 220" -> "УРОН 220" */
    for (int i = 0; i < TR_N; i++) {
        size_t l = strlen(TR[i].en);
        if (l >= 3 && l > bl && strncmp(s, TR[i].en, l) == 0 && (TR[i].en[l - 1] == ' ' || TR[i].en[l - 1] == ':')) { bl = l; best = i; }
    }
    size_t n = 0;
    if (best >= 0) { n = (size_t)snprintf(o, 256, "%s", TR[best].ru); s += bl; }
    tr_words(s, o, n);                                     /* остальное по словам: неизвестные слова остаются как есть */
    return o;
}
/* следующий символ UTF-8 в верхнем регистре; кириллица возвращается кодом >= 0x400 */
static int u8next(const char **ps) {
    const unsigned char *s = (const unsigned char *)*ps; int c = *s;
    if (c < 0x80) { *ps += 1; return c >= 'a' && c <= 'z' ? c - 32 : c; }
    if ((c & 0xE0) == 0xC0 && s[1]) { c = ((c & 31) << 6) | (s[1] & 63); *ps += 2; }
    else { *ps += 1; return '?'; }
    if (c >= 0x430 && c <= 0x44F) c -= 32;
    else if (c == 0x451) c = 0x401;
    return c;
}
static int text_len(const char *s) { int n = 0; while (*s) { u8next(&s); n++; } return n; }
static float text_w(const char *s, float sc) { return (float)text_len(tr(s)) * 6 * cell_of(sc); }
static float text(Batch *b, float x, float y, float sc, const char *s, uint32_t col, float al) {
    (void)col; col = TEXT_COLOR; sc = cell_of(sc); s = tr(s);
    while (*s) {
        int c = u8next(&s); const uint8_t *g = NULL;
        if (c >= 0x410 && c <= 0x42F) g = FGC[c - 0x410];
        else if (c == 0x401) g = FGC[32];
        else if (c != ' ' && c < 128) { const char *p = strchr(FCH, c); if (p && *p) g = FG[p - FCH]; }
        if (g) for (int r = 0; r < 7; r++) {
            int run = -1;
            for (int k = 0; k <= 5; k++) {
                int on = k < 5 && (g[r] & (1 << (4 - k)));
                if (on && run < 0) run = k;
                if (!on && run >= 0) { q2(b, x + run * sc, y + r * sc, (k - run) * sc, sc, col, al); run = -1; }
            }
        }
        x += 6 * sc;
    }
    return x;
}
