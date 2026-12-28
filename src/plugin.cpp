// Transporte de carros. Quatro ações: tampa, rampa, engate e limpeza, só pela lista que o Enter abre atrás do caminhão, e uma tela que cria os veículos.
// Com test_menu=1, uma página põe o que é preciso para testar. A versão pública (CT_PUBLIC) sai sem ela, sem o Debug e sem a escolha das rodas.
//
// O menu só deixa pedidos; todo o trabalho com o jogo é feito no laço do script.
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <iterator>
static void say(bool show, const char* format, ...);
#include "deck.h"
#include "bodies.h"
#include "loads.h"
#include "kerosene_addon.h"

#define MOD_ID "cartransport.vi"
#define MOD_NAME_EN "Car Transport"  // o nome fixo, que as ferramentas leem do arquivo
#define BUILD_NUMBER "2.3.7"
#ifdef CT_PUBLIC
#define MOD_VERSION "2.0.0"
static constexpr bool PUBLIC = true;
#else
#define MOD_VERSION BUILD_NUMBER
static constexpr bool PUBLIC = false;
#endif

static const int REAR_DOOR = 5;    // tampa ou rampa traseira (medido no levantamento de 23/12/2026)
static const float STILL = 1.0f;   // m/s
static const float PI = 3.14159265f;

// Inglês por padrão; português pela opção de idioma do menu.
static volatile bool g_portuguese;
static const char* T(const char* pt, const char* en) { return g_portuguese ? pt : en; }
struct Text {
    const char *pt, *en;
    operator const char*() const { return T(pt, en); }
};
static const Text MOD_NAME = {"Transporte de carros", MOD_NAME_EN};

static HMODULE g_module;
static const KeroseneApiV1* volatile g_kerosene;
enum { GATE, RAMP, CLEAR, HITCH, ACTIONS };
static KeroItem g_enabledRow;
static bool g_savedOn;  // a escolha guardada: o "Turn Everything Off" desliga sem mudar isto
static bool g_testMenu;
static wchar_t g_ini[MAX_PATH];                // CarTransport.ini, ao lado do mod
static volatile bool g_lockWanted = false;   // travar o caminhão enquanto a rampa existe
static volatile bool g_debugShot, g_wantsShot;  // Debug: um print quando o Limpar falhar, e um a pedido
static volatile bool g_enabled, g_wants[ACTIONS], g_wantsCreate, g_wantsBody, g_wantsDelete, g_allOff, g_tie = true;
static volatile int g_wantsTest = -1;  // posição em TESTS
static volatile bool g_leaving;        // o mod está sendo descarregado
static Vehicle g_target;               // o caminhão da lista: a ação escolhida nela vale para ele, e não para o mais perto

// ---------- Avisos ----------
// O registro do próprio mod, só com log=1, test_menu=1 ou com o Debug ligado: o do ViceHook recomeça a cada abertura do jogo, e este guarda os testes anteriores.
static HANDLE g_file = INVALID_HANDLE_VALUE;
static void writeFile(const char* text) {
    if (g_file == INVALID_HANDLE_VALUE) return;
    SYSTEMTIME t;
    GetLocalTime(&t);
    char line[360];
    const int n = snprintf(line, sizeof line, "%02d:%02d:%02d.%03d %s\r\n", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, text);
    DWORD done = 0;
    if (n > 0) WriteFile(g_file, line, static_cast<DWORD>(std::min(n, static_cast<int>(sizeof line) - 1)), &done, nullptr);
}
static void openFile(const wchar_t* path, const wchar_t* older) {
    if (g_file != INVALID_HANDLE_VALUE) return;
    WIN32_FILE_ATTRIBUTE_DATA had{};
    if (GetFileAttributesExW(path, GetFileExInfoStandard, &had) && (had.nFileSizeHigh || had.nFileSizeLow > 2000000)) MoveFileExW(path, older, MOVEFILE_REPLACE_EXISTING);
    g_file = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    SYSTEMTIME t;
    GetLocalTime(&t);
    char head[80];
    snprintf(head, sizeof head, "===== %04d-%02d-%02d, version %s =====", t.wYear, t.wMonth, t.wDay, PUBLIC ? MOD_VERSION " (" BUILD_NUMBER ")" : MOD_VERSION);
    writeFile(head);
}
static void say(bool show, const char* format, ...) {
    char text[300] = "[CarTransport] ";
    const size_t prefix = 15;
    va_list args;
    va_start(args, format);
    vsnprintf(text + prefix, sizeof text - prefix, format, args);
    va_end(args);
    logLine(text);
    writeFile(text + prefix);
    if (!show) return;
    const KeroseneApiV1* k = g_kerosene;
    if (k) k->notify(k->context, text + prefix);
    else showNotification(text + prefix);
}
static unsigned long long key64(Entity e) { return static_cast<unsigned long long>(modelOf(e)); }

// ---------- Debug: os prints ----------
// O ViceHook grava o próximo quadro do jogo, sem os menus e sem parar o script.
static bool besideMod(wchar_t (&path)[MAX_PATH], const wchar_t* tail) {  // CarTransport + TAIL, na pasta do mod
    const size_t stem = wcslen(g_ini);
    if (stem < 4 || stem - 4 + wcslen(tail) >= MAX_PATH) return false;
    wcscpy_s(path, g_ini);
    wcscpy_s(path + stem - 4, MAX_PATH - (stem - 4), tail);
    return true;
}
static void openLog() {
    wchar_t path[MAX_PATH], older[MAX_PATH];
    if (besideMod(path, L"-log.txt") && besideMod(older, L"-log-old.txt")) openFile(path, older);
}
static struct {
    int id;  // 0: vaga
    char name[60];
} g_shots[4];
static void photograph(const char* why) {
    wchar_t folder[MAX_PATH], path[MAX_PATH], tail[100];
    if (!besideMod(folder, L"-prints")) return;
    CreateDirectoryW(folder, nullptr);
    if (!besideMod(path, L"-prints\\*.png")) return;
    WIN32_FIND_DATAW found;
    int had = 0;
    const HANDLE search = FindFirstFileW(path, &found);
    if (search != INVALID_HANDLE_VALUE) {
        do ++had;
        while (had < 100 && FindNextFileW(search, &found));
        FindClose(search);
    }
    if (had >= 100) return say(true, T("já há 100 prints guardados: apague a pasta CarTransport-prints", "there are 100 screenshots already: delete the CarTransport-prints folder"));
    SYSTEMTIME t;
    GetLocalTime(&t);
    char name[60], utf8[MAX_PATH * 3];
    snprintf(name, sizeof name, "%04d-%02d-%02d_%02d-%02d-%02d-%03d_%s", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, why);
    swprintf_s(tail, L"-prints\\%hs.png", name);
    if (!besideMod(path, tail) || !WideCharToMultiByte(CP_UTF8, 0, path, -1, utf8, sizeof utf8, nullptr, nullptr)) return;
    for (auto& shot : g_shots) {
        if (shot.id) continue;
        shot.id = std::max(captureScreen(utf8, FALSE), 0);
        if (!shot.id) break;
        snprintf(shot.name, sizeof shot.name, "%s", name);
        return say(false, "print: asked for %s", name);
    }
    say(true, T("o print falhou", "the screenshot failed"));
}
static void watchShots() {
    if (g_debugShot && g_file == INVALID_HANDLE_VALUE) {
        static bool tried;
        if (!tried) openLog();
        tried = true;
    }
    for (auto& shot : g_shots) {
        const int state = shot.id ? captureScreenState(shot.id) : 0;
        if (!state) continue;
        shot.id = 0;
        if (state == 1) say(true, T("print guardado: %s", "screenshot saved: %s"), shot.name);
        else say(true, T("o print falhou", "the screenshot failed"));
    }
}

// ---------- O jogador e os veículos ----------
static Ped player() { return PLAYER::PLAYER_PED_ID(); }
static bool inVehicle() { return PED::IS_PED_IN_ANY_VEHICLE(player(), FALSE, FALSE, FALSE); }
static Vehicle ownVehicle() { return inVehicle() ? PED::GET_VEHICLE_PED_IS_USING(player(), FALSE) : Vehicle{}; }
static bool exists(Entity e) { return e.valid() && ENTITY::DOES_ENTITY_EXIST(e); }
static Vector3 at(Entity e) { return ENTITY::GET_ENTITY_COORDS(e, FALSE); }
static Vector3 toWorld(Entity e, const Vector3& local) { return ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(e, local); }
static Vector3 toLocal(Entity e, const Vector3& world) { return ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(e, world); }
static Vector3 plus(const Vector3& a, const Vector3& b) { return Vector3{a.x + b.x, a.y + b.y, a.z + b.z}; }
static Vector3 times(const Vector3& a, float f) { return Vector3{a.x * f, a.y * f, a.z * f}; }
static float distanceToBox(const Vector3& local, const Box& b) {  // no plano, zero se estiver dentro
    const float x = std::max({b.low.x - local.x, 0.0f, local.x - b.high.x}), y = std::max({b.low.y - local.y, 0.0f, local.y - b.high.y});
    return sqrtf(x * x + y * y);
}
static bool sizeOf(Entity e, Box* box) {  // também para objetos pequenos
    alignas(16) float low[4] = {}, high[4] = {};
    vh::invoke<void>(0x2FAB58182347222Aull, modelOf(e), reinterpret_cast<Any>(low), reinterpret_cast<Any>(high));  // GET_MODEL_DIMENSIONS
    box->low = Vector3{low[0], low[1], low[2]};
    box->high = Vector3{high[0], high[1], high[2]};
    return high[0] > low[0] && high[1] > low[1] && high[2] > low[2] && high[1] - low[1] < 60.0f && high[2] - low[2] < 30.0f;
}
static bool erase(Entity e) {
    if (!exists(e)) return true;
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(e, TRUE, TRUE);
    alignas(16) Entity copy = e;  // o jogo escreve no ponteiro
    ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&copy));
    return !ENTITY::DOES_ENTITY_EXIST(e);
}
static Vehicle trailerOf(Vehicle v) {
    alignas(16) Vehicle trailer{};
    if (!VEHICLE::GET_VEHICLE_TRAILER_VEHICLE(v, reinterpret_cast<Any>(&trailer)) || !exists(trailer)) return Vehicle{};
    return trailer;
}

// Os caminhões com a tampa escondida, e onde fica a dobradiça: o osso dela pode sumir junto.
static struct {
    Vehicle v;
    Vector3 boot;
} g_hidden[8];
static int hiddenIndex(Vehicle v) {
    for (int i = 0; i < 8; ++i)
        if (g_hidden[i].v.valid() && g_hidden[i].v == v) return i;
    return -1;
}
static bool bootOf(Vehicle v, Vector3* boot) {
    const int index = hiddenIndex(v);
    if (index < 0) return boneAt(v, BOOT, boot);
    *boot = g_hidden[index].boot;
    return true;
}
// O piso firme (página de testes): uma chapa invisível, solta e fixa no mundo, na altura em que o piso é desenhado.
// O caminhão fica congelado enquanto ela existe, e ela sai antes de ele andar.
static struct {
    Object sheet;
    Vehicle truck;
    Deck deck{};       // com a altura da chapa: é a que a rampa e o resto usam
    float solid = 0;   // a altura medida pelos raios
    Box size{};
    Vector3 truckAt;
    bool frozen = false, ready = false, kept = false;  // kept: o mod pediu ao jogo para não recolher o caminhão
} g_floor;
static void watchFloor();
// O piso de um veículo. Nos modelos com dobradiça conhecida vale ela; nos outros, a medida.
static bool deckNow(Vehicle v, Deck* deck) {
    if (g_floor.ready && g_floor.truck == v && exists(g_floor.sheet)) {  // a chapa tapa o caminhão para os raios
        *deck = g_floor.deck;
        return true;
    }
    if (!isPlatform(v)) return measureDeck(v, deck, player());
    static const int SEAT = joaat("seat_dside_f"), HITCH = joaat("attach_male");
    Box box;
    Vector3 edge, limit;
    if (!boxOf(v, &box) || !bootOf(v, &edge)) return false;
    deck->rear = edge.y;
    deck->height = edge.z;
    deck->front = box.high.y - 1.0f;  // até onde o piso vai na frente: o banco do motorista ou o engate
    if (boneAt(v, SEAT, &limit)) deck->front = limit.y - 0.9f;
    else if (boneAt(v, HITCH, &limit)) deck->front = limit.y - 0.9f;
    return deck->front - deck->rear > 1.5f;
}
// Para o aviso na tela: a medida guardada por alguns segundos, e no máximo uma nova por chamada.
struct Seen {
    Vehicle v;
    uint64_t model;
    bool good;
    ULONGLONG until;
};
static Seen g_seen[16];
static void forgetDeck(Vehicle v) {
    for (Seen& s : g_seen)
        if (s.v == v) s = Seen{};
}
static bool deckSeen(Vehicle v, bool* measured) {
    static int next;
    const ULONGLONG now = GetTickCount64();
    for (Seen& s : g_seen)
        if (s.v.valid() && s.v == v && s.model == modelOf(v) && now < s.until) return s.good;
    if (*measured) return false;
    *measured = true;
    Deck deck;
    const bool good = deckNow(v, &deck);
    forgetDeck(v);
    g_seen[next] = Seen{v, modelOf(v), good, now + (good ? 30000u : 15000u)};
    next = (next + 1) % 16;
    return good;
}

// ---------- O que o mod criou ----------
struct Made {
    Vehicle v;
    uint64_t model;
    bool test;  // "Apagar tudo" apaga
};
static Made g_made[40];
static int g_madeCount;
static Entity g_props[60];
static int g_propCount;
static Vehicle g_last;   // o último caminhão ou carretinha criado pelo menu
static Vehicle g_spare;  // um veículo em preparo
static void letGo(Vehicle v) {
    if (!exists(v)) return;
    ENTITY::FREEZE_ENTITY_POSITION(v, FALSE);  // só passa por aqui o que o mod criou
    alignas(16) Entity copy = v;
    ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(reinterpret_cast<Any>(&copy));
}
static void remember(Vehicle v, bool test) {
    if (g_madeCount >= static_cast<int>(std::size(g_made))) {
        letGo(g_made[0].v);
        std::move(g_made + 1, g_made + g_madeCount, g_made);
        --g_madeCount;
    }
    g_made[g_madeCount++] = Made{v, modelOf(v), test};
}
static int madeIndex(Vehicle v) {
    for (int i = 0; i < g_madeCount; ++i)
        if (g_made[i].v == v && g_made[i].model == modelOf(v)) return i;
    return -1;
}
static bool isOurProp(Entity e) {
    for (int i = 0; i < g_propCount; ++i)
        if (g_props[i] == e) return true;
    return false;
}
static void watchMade() {  // longe do jogador, o jogo pode recolher
    const Vector3 me = at(player());
    for (int i = g_madeCount - 1; i >= 0; --i) {
        const bool gone = !exists(g_made[i].v);
        if (!gone && length(at(g_made[i].v) - me) < 250.0f) continue;
        if (!gone) letGo(g_made[i].v);
        g_made[i] = g_made[--g_madeCount];
    }
    for (int i = g_propCount - 1; i >= 0; --i)
        if (!exists(g_props[i])) g_props[i] = g_props[--g_propCount];
        else if (length(at(g_props[i]) - me) > 250.0f) {
            erase(g_props[i]);
            g_props[i] = g_props[--g_propCount];
        }
}

// ---------- A rampa ----------
// Uma chapa do jogo, solta e fixa no mundo. Presa ao caminhão, ela não segura um carro (visto na 1.28).
static const uint64_t SHEET = 0xE402052CD5382EF2ull;  // prop_am_steel_sheet_01a: 2,74 x 6,70 x 0,05 m
static const float FAR_AWAY = 5.0f;  // a rampa fica até o caminhão se afastar isto
static const float GAP = 0.06f, STEEPEST = 24.0f * PI / 180.0f;
static const uint64_t PLANK = 0x92AC93D9399BD81Bull;  // prop_am_wood_plank_01b: 0,04 x 0,28 x 3,32 m, comprida no eixo z
static const float STEEPEST_NARROW = 30.0f * PI / 180.0f;
static struct {
    Object sheet;
    Object more[2];       // a de moto: três tábuas lado a lado
    bool opening = false;  // ainda não ficou pronta: na caminhonete, se falhar, a tampa fica aberta
    bool narrow = false;  // a de moto, nas caminhonetes
    Vehicle truck;
    Box size;
    Vector3 truckAt, truckFront;
    float rear = 0, height = 0, angle = 0;
    float hinge = 0;    // com tampa: a dobradiça, no fim do piso; rear é a ponta da tampa aberta
    bool gate = false;  // o mod abriu a tampa e fecha ao recolher
    bool ready = false, kept = false;  // kept: o mod pediu ao jogo para não recolher o caminhão
    bool locked = false;  // o caminhão está travado no lugar enquanto a rampa existe
} g_ramp;
static float sheetLength() { return g_ramp.narrow ? g_ramp.size.high.z - g_ramp.size.low.z : g_ramp.size.high.y - g_ramp.size.low.y; }
static bool isRampPiece(Entity e) { return e == g_ramp.sheet || (e.valid() && e == g_floor.sheet) || (e.valid() && (e == g_ramp.more[0] || e == g_ramp.more[1])); }
static void setSolid(bool solid) {
    for (const Object& o : {g_ramp.sheet, g_ramp.more[0], g_ramp.more[1]}) {
        if (!exists(o)) continue;
        ENTITY::SET_ENTITY_COLLISION(o, solid ? TRUE : FALSE, solid ? TRUE : FALSE, FALSE);
        ENTITY::FREEZE_ENTITY_POSITION(o, TRUE);
    }
}
static bool shutBlocked(Vehicle v, float hinge, float spare, bool* byRider = nullptr);
static float gateSpare(Vehicle v);
static void noteOpen(Vehicle v, bool open);

// Um ponto da rampa visto do caminhão: X para o lado e DOWN para trás, a partir da borda.
static Vector3 onLane(float rear, float x, float down, float z) { return Vector3{x, rear - down, z}; }
// Põe a chapa: OUT é quanto já saiu de dentro da prancha, ANGLE a inclinação e SINK quanto está abaixo do piso.
static void placeSheet(float out, float angle, float sink) {
    const float c = cosf(angle), s = sinf(angle), inside = sheetLength() - out;
    // A borda de cima da frente da chapa, vista do caminhão. Ela gira em volta da borda da prancha.
    const Vector3 lip{0, g_ramp.rear - GAP + c * inside, g_ramp.height - sink + s * inside};
    const Vector3 zero = toWorld(g_ramp.truck, Vector3{0, 0, 0});
    Pose p;
    if (g_ramp.narrow) {  // na tábua, a espessura é o x, a largura o y e o comprimento o z
        const Box& t = g_ramp.size;
        const float wide = t.high.y - t.low.y + 0.01f;
        p.right = toWorld(g_ramp.truck, Vector3{0, -s, c}) - zero;
        p.front = toWorld(g_ramp.truck, Vector3{1, 0, 0}) - zero;
        p.up = toWorld(g_ramp.truck, Vector3{0, c, s}) - zero;
        const Vector3 off = plus(plus(times(p.right, t.high.x), times(p.front, (t.low.y + t.high.y) / 2)), times(p.up, t.high.z));
        const Object pieces[3] = {g_ramp.sheet, g_ramp.more[0], g_ramp.more[1]};
        for (int i = 0; i < 3; ++i) {
            if (!exists(pieces[i])) continue;
            const float x = i == 0 ? 0.0f : i == 1 ? -wide : wide;
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(pieces[i], toWorld(g_ramp.truck, Vector3{x, lip.y, lip.z}) - off, FALSE, FALSE, FALSE, 0.0f);
            ENTITY::SET_ENTITY_ROTATION(pieces[i], turnOf(p), 2, TRUE);
        }
        return;
    }
    p.right = toWorld(g_ramp.truck, Vector3{1, 0, 0}) - zero;
    p.front = toWorld(g_ramp.truck, Vector3{0, c, s}) - zero;
    p.up = toWorld(g_ramp.truck, Vector3{0, -s, c}) - zero;
    const Box& b = g_ramp.size;
    const Vector3 off = plus(plus(times(p.right, (b.low.x + b.high.x) / 2), times(p.front, b.high.y)), times(p.up, b.high.z));
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(g_ramp.sheet, toWorld(g_ramp.truck, onLane(g_ramp.rear, 0, GAP - c * inside, lip.z)) - off, FALSE, FALSE, FALSE, 0.0f);
    ENTITY::SET_ENTITY_ROTATION(g_ramp.sheet, turnOf(p), 2, TRUE);
}
// Um veículo ou o jogador em cima da tampa aberta?
static bool gateBusy(Vehicle truck, float hinge, float tip) {
    if (!inVehicle()) {
        const Vector3 p = toLocal(truck, at(player()));
        if (fabsf(p.x) < 1.6f && p.y < hinge + 0.4f && p.y > tip - 0.6f && p.z > -2.5f && p.z < 4.0f) return true;
    }
    Vehicle around[60];
    const int count = vehiclesNear(at(truck), SCAN_RADIUS, around, 60);
    for (int i = 0; i < count; ++i) {
        Box b;
        if (around[i] == truck || !boxOf(around[i], &b)) continue;
        const Vector3 p = toLocal(truck, at(around[i]));
        const float half = (b.high.y - b.low.y) / 2;
        if (fabsf(p.x) < 2.4f && fabsf(p.z) < 4.0f && p.y - half < hinge && p.y + half > tip - 0.2f) return true;
    }
    return false;
}
// Um carro subindo empurrava o caminhão. Travado, ele não sai do lugar; solta para o jogador dirigir e quando a rampa sai.
static void lockTruck(bool on) {
    if (on == g_ramp.locked) return;
    g_ramp.locked = on;
    if (!exists(g_ramp.truck)) return;
    if (on) ENTITY::FREEZE_ENTITY_POSITION(g_ramp.truck, TRUE);
    else if (!(g_floor.frozen && g_floor.truck == g_ramp.truck)) ENTITY::FREEZE_ENTITY_POSITION(g_ramp.truck, FALSE);  // o piso firme também o trava
    say(false, "ramp: truck %s", on ? "locked" : "unlocked");
}
static Vehicle g_refused;  // a caminhonete em que a rampa não coube: o próximo toque só fecha a tampa
static bool openOrShut(Vehicle v, bool open);
static void dropRamp(const char* why) {
    lockTruck(false);  // antes da tampa, que precisa se mexer
    if (exists(g_ramp.sheet)) {
        say(false, "ramp: removed, %s", why);
        erase(g_ramp.sheet);
    }
    for (Object& o : g_ramp.more) {
        erase(o);
        o = Object{};
    }
    if (g_ramp.gate && g_ramp.narrow && g_ramp.opening && !g_leaving && g_enabled && exists(g_ramp.truck)) {
        noteOpen(g_ramp.truck, true);
        g_refused = g_ramp.truck;
        g_ramp.gate = false;
    }
    if (g_ramp.gate && exists(g_ramp.truck)) {
        const bool busy = g_ramp.narrow ? shutBlocked(g_ramp.truck, g_ramp.hinge, gateSpare(g_ramp.truck)) : gateBusy(g_ramp.truck, g_ramp.hinge, g_ramp.rear);
        noteOpen(g_ramp.truck, busy);
        if (busy) say(true, T("a tampa ficou aberta: tem algo nela", "the tailgate stays open: something is on it"));
        else VEHICLE::SET_VEHICLE_DOOR_SHUT(g_ramp.truck, REAR_DOOR, FALSE);
    }
    g_ramp.gate = false;
    if (g_ramp.kept && exists(g_ramp.truck) && madeIndex(g_ramp.truck) < 0) {
        alignas(16) Entity copy = g_ramp.truck;
        ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(reinterpret_cast<Any>(&copy));
    }
    g_ramp.kept = g_ramp.narrow = g_ramp.opening = false;
    g_ramp.sheet = Object{};
    g_ramp.truck = Vehicle{};
    g_ramp.ready = false;
}
static bool truckMoved() {
    if (!exists(g_ramp.truck)) return true;
    const Vector3 zero = at(g_ramp.truck), front = toWorld(g_ramp.truck, Vector3{0, 1, 0}) - toWorld(g_ramp.truck, Vector3{0, 0, 0});
    return length(zero - g_ramp.truckAt) > 0.35f || length(front - g_ramp.truckFront) > (g_ramp.narrow ? 0.14f : 0.06f);  // a caminhonete balança mais
}
// Um veículo ou o jogador na faixa atrás da prancha, até LENGTH metros. Vale antes de criar e antes de recolher.
static bool playerInLane(Vehicle truck, float rear, float reach) {
    if (inVehicle()) return false;
    const Vector3 p = toLocal(truck, at(player()));
    return fabsf(p.x) < (g_ramp.narrow ? 0.8f : 1.6f) && p.y > rear - reach - 0.2f && p.y < rear + 0.1f && p.z > -3.5f && p.z < 4.0f;
}
static bool laneBusy(Vehicle truck, float rear, float reach, bool withPlayer = true) {
    const auto inLane = [&](const Vector3& p, float wide, float along) {
        return fabsf(p.x) < (g_ramp.narrow ? 0.5f : 1.4f) + wide && p.y > rear - reach - along && p.y < rear + along * 0.5f && p.z > -3.5f && p.z < 4.0f;
    };
    Vehicle around[60];
    const int count = vehiclesNear(at(truck), SCAN_RADIUS + 5.0f, around, 60);
    for (int i = 0; i < count; ++i) {
        Box b;
        if (around[i] == truck || around[i] == trailerOf(truck) || !boxOf(around[i], &b)) continue;
        const Vector3 p = toLocal(truck, at(around[i]));
        if (inLane(p, (b.high.x - b.low.x) / 2, (b.high.y - b.low.y) / 2) && !(isOnTop(around[i], truck) && p.y > rear + 0.5f)) {
            say(false, "ramp: 0x%016llX in the lane, at %.2f %.2f %.2f", key64(around[i]), p.x, p.y, p.z);
            return true;
        }
    }
    return withPlayer && playerInLane(truck, rear, reach);
}
static bool isDriven(Vehicle truck);
// Um veículo em cima da chapa, vista dela mesma: vale também com o caminhão fora do lugar.
static bool isHeld(Vehicle v);
static bool onSheet() {
    if (!exists(g_ramp.sheet)) return false;
    Vehicle around[60];
    const int count = vehiclesNear(at(g_ramp.sheet), 12.0f, around, 60);
    for (int i = 0; i < count; ++i) {
        Box b;
        if (around[i] == g_ramp.truck || !boxOf(around[i], &b) || isHeld(around[i])) continue;
        if (exists(g_ramp.truck) && isOnTop(around[i], g_ramp.truck) && toLocal(g_ramp.truck, at(around[i])).y - (b.high.y - b.low.y) / 2 > g_ramp.rear - 0.3f) continue;  // inteiro na prancha
        const Vector3 p = toLocal(g_ramp.sheet, at(around[i]));
        const float wide = (b.high.x - b.low.x) / 2 + (g_ramp.narrow ? 0.4f : 0.0f), along = (b.high.y - b.low.y) / 2;
        const float side = g_ramp.narrow ? p.y : p.x, down = g_ramp.narrow ? p.z : p.y, over = g_ramp.narrow ? p.x : p.z;  // na tábua, o comprimento é o z
        const Box& t = g_ramp.size;
        const float left = g_ramp.narrow ? t.low.y : t.low.x, right = g_ramp.narrow ? t.high.y : t.high.x;
        const float low = g_ramp.narrow ? t.low.z : t.low.y, high = g_ramp.narrow ? t.high.z : t.high.y;
        if (side > left - wide && side < right + wide && down > low - along && down < high + along && fabsf(over) < 2.5f) return true;
    }
    return false;
}
static bool rampBusy() { return truckMoved() ? onSheet() : laneBusy(g_ramp.truck, g_ramp.rear, sheetLength(), false); }
// A inclinação em que a ponta de trás encosta no chão.
static bool findAngle(Vehicle truck, const Deck& deck, float reach, float* angle) {
    float before = 0;
    for (int i = 0; i <= 32; ++i) {
        const float a = static_cast<float>(i) * PI / 180.0f;
        const Vector3 tip = toWorld(truck, onLane(deck.rear, 0, GAP + cosf(a) * reach, deck.height - sinf(a) * reach));
        float ground = 0;
        if (!groundAt(tip, &ground)) return false;
        const float over = tip.z - (ground + 0.06f);
        if (over <= 0) {
            *angle = i == 0 ? 0.0f : a - PI / 180.0f * (-over / (before - over));
            return true;
        }
        before = over;
    }
    return false;
}
// Algo parado no caminho da rampa? Três raios logo acima dela, da borda até a ponta.
static bool pathBlocked(Vehicle truck, const Deck& deck, float reach, float angle) {
    // Um carro em cima pode passar da borda: o caminho começa depois dele, senão a rampa não sai para ele descer.
    float skip = 0.4f;
    Vehicle around[60];
    const int count = vehiclesNear(at(truck), SCAN_RADIUS + 5.0f, around, 60);
    for (int i = 0; i < count; ++i) {
        Box b;
        if (around[i] == truck || !boxOf(around[i], &b) || !isOnTop(around[i], truck)) continue;
        const float past = deck.rear - (toLocal(truck, at(around[i])).y - (b.high.y - b.low.y) / 2);
        if (past > 0 && past < 3.0f) skip = fmaxf(skip, past + 0.2f);
    }
    if (skip > 0.4f) say(false, "ramp: a loaded car goes %.2f m past the edge", skip - 0.2f);
    for (const float side : {-1.1f, 0.0f, 1.1f}) {
        const float x = g_ramp.narrow ? side * 0.38f : side;
        Vector3 hit;
        if (probeLine(truck, onLane(deck.rear, x, skip, deck.height - skip * tanf(angle) + 0.5f), onLane(deck.rear, x, cosf(angle) * reach, deck.height - sinf(angle) * reach + 0.5f), 511, player(), &hit) < 0) return true;
    }
    return false;
}
static bool wait() {  // um quadro da animação; false: é para parar
    WAIT(0);
    if (!g_leaving) watchFloor();
    return !g_leaving && g_enabled && exists(g_ramp.sheet) && !truckMoved();
}
static bool animate(bool opening) {
    static const float SLIDE = 1100.0f, TURN = 1100.0f, HIDDEN = 0.07f;
    const auto soft = [](float t) { return t * t * (3 - 2 * t); };
    const ULONGLONG start = GetTickCount64();
    const float shown = g_ramp.narrow ? 0.55f : 0.0f;  // a caçamba é curta: a tábua já aparece saindo dela
    for (;;) {
        const float ms = static_cast<float>(GetTickCount64() - start);
        const float done = fminf(ms, SLIDE + TURN), t = opening ? done : SLIDE + TURN - done;
        const float slide = soft(clamp1(t / SLIDE)), turn = soft(clamp1(fmaxf(0.0f, t - SLIDE) / TURN));
        placeSheet(sheetLength() * (shown + (1 - shown) * slide), g_ramp.angle * turn, HIDDEN * (1 - turn));
        if (ms >= SLIDE + TURN) return true;
        if (!wait()) return false;
    }
}
// A medida vai de 20 em 20 cm e para onde o piso começa a descer. Daqui anda para trás, de 2 em 2 cm,
// acompanhando o piso, até a ponta de verdade: a chapa sai dela, e não de baixo da prancha.
static uint32_t bedKey(Vehicle v);  // muda com a carroceria
static void refineEdge(Vehicle truck, Deck* deck) {
    Box box;
    if (isPlatform(truck) || !boxOf(truck, &box)) return;
    const float before = deck->rear, floor = deck->height;
    float edge = before, height = floor;
    int misses = 0;
    bool loaded = false;
    Vehicle around[60];
    for (int i = 0, n = vehiclesNear(at(truck), SCAN_RADIUS + 5.0f, around, 60); i < n && !loaded; ++i) loaded = !(around[i] == truck) && isOnTop(around[i], truck);
    // Um carro em cima tapa a borda para os raios que vêm do alto: com ele, começam logo acima do piso, por baixo do carro.
    const auto down = [&](float x, float y, float* z) {
        if (!loaded) return probeDown(truck, x, y, box, 511, player(), z);
        Vector3 hit;
        const int result = probeLine(truck, Vector3{x, y, height + 0.12f}, Vector3{x, y, floor - 0.35f}, 511, player(), &hit);
        if (result > 0) *z = hit.z;
        return result;
    };
    const int patience = loaded ? 12 : 6;
    // Piso em dois trilhos, com um vão no meio (o Tipper da Emilio's): o meio não conta, e bastam os trilhos dos dois lados.
    const auto onFloor = [&](float x, float y) {
        float z = 0;
        return down(x, y, &z) > 0 && fabsf(z - floor) < 0.06f;
    };
    bool rails = true;
    for (const float y : {before + 0.3f, before + 0.7f})
        rails = rails && !onFloor(-0.3f, y) && !onFloor(0.3f, y) && onFloor(-0.8f, y) && onFloor(0.8f, y);
    for (float y = before; y > fminf(before, box.low.y) - 2.5f && misses < patience; y -= 0.02f) {
        float top = -100.0f;
        int wide = 0, outer = 0;  // a ponta tem a largura do piso; um gancho ou um para-choque estreito não conta
        for (const float x : {-0.8f, -0.3f, 0.3f, 0.8f}) {
            float z = 0;
            if (down(x, y, &z) <= 0 || fabsf(z - height) > 0.06f || floor - z > 0.25f) continue;
            top = fmaxf(top, z);
            ++wide;
            if (fabsf(x) > 0.5f) ++outer;
        }
        if (rails ? outer < 2 : wide < 3 && !(loaded && wide - outer == 2)) {  // as rodas do carro tapam os lados: basta o meio
            ++misses;
            continue;
        }
        misses = 0;
        edge = y;
        height = top;
    }
    // Um carro em cima tapa a borda: vale a que foi medida com a prancha livre.
    static struct {
        Vehicle v;
        uint32_t bed;
        float rear, height;
    } seen[8];
    static int next;
    int known = -1;
    const uint32_t bed = bedKey(truck);
    for (int i = 0; i < 8; ++i)
        if (seen[i].v.valid() && seen[i].v == truck && seen[i].bed == bed) known = i;
    if (loaded && known >= 0 && fabsf(edge - seen[known].rear) < 3.0f) {
        edge = seen[known].rear;
        height = seen[known].height;
    } else if (!loaded) {
        if (known < 0) known = next++ % 8;
        seen[known] = {truck, bed, edge, height};
    }
    deck->rear = edge;
    deck->height = height;
    say(false, "ramp: edge at %.2f high %.2f, measured %.2f high %.2f, box ends at %.2f, rails %d, loaded %d", edge, height, before, floor, box.low.y, rails ? 1 : 0, loaded ? 1 : 0);
}
static bool isFlapOpen(Vehicle v);
static bool ghostGate(Vehicle v);
static bool showGate(Vehicle v, const Vector3& boot);
// Os que têm uma tampa que abre reta para trás: a rampa sai da ponta dela.
static bool hasGate(Vehicle v) { return modelOf(v) == 0x37BBC46694970469ull; }  // wastelander
// Abre a tampa e passa a borda para a ponta dela. false: não deu, e a tampa volta a fechar em dropRamp.
static bool openGate(Vehicle truck, Deck* deck) {
    const float hinge = deck->rear, floor = deck->height;
    // De pé, a altura da tampa dá o comprimento dela aberta: raios de trás para a frente, de baixo para cima.
    float tall = 0;
    if (!isFlapOpen(truck)) {
        for (float z = 0.08f; z < 2.5f; z += 0.04f) {
            Vector3 hit;
            if (probeLine(truck, Vector3{0.0f, hinge - 1.0f, floor + z}, Vector3{0.0f, hinge + 0.4f, floor + z}, 511, player(), &hit) <= 0) break;
            tall = z;
        }
        VEHICLE::SET_VEHICLE_DOOR_OPEN(truck, REAR_DOOR, FALSE, FALSE);
        g_ramp.gate = true;
        const ULONGLONG start = GetTickCount64();
        while (GetTickCount64() - start < 5000) {
            WAIT(100);
            if (g_leaving || !g_enabled || !exists(truck)) return false;
            if (GetTickCount64() - start > 800 && VEHICLE::IS_VEHICLE_DOOR_FULLY_OPEN(truck, REAR_DOOR)) break;
        }
        WAIT(300);  // até parar de balançar
        if (g_leaving || !exists(truck)) return false;
    }
    Box box;
    if (!boxOf(truck, &box)) return false;
    const int enough = isPickup(truck) ? 3 : 10;  // a tampa da caminhonete sai de 10 a 50 cm
    // Aberta: anda para trás a partir da dobradiça até o último ponto da tampa.
    float tip = hinge, height = floor;
    int misses = 0, hits = 0;
    for (float y = hinge - 0.02f; y > hinge - 3.0f && misses < 8; y -= 0.02f) {
        float top = -100.0f;
        for (const float x : {-0.7f, 0.0f, 0.7f}) {
            float z = 0;
            if (probeDown(truck, x, y, box, 511, player(), &z) > 0 && fabsf(z - height) < 0.2f) top = fmaxf(top, z);
        }
        if (top <= -100.0f) {
            ++misses;
            continue;
        }
        misses = 0;
        ++hits;
        tip = y;
        height = top;
    }
    say(false, "gate: open %d, hinge %.2f at %.2f, stood %.2f m tall, tip by rays %.2f at %.2f (%d hits)", VEHICLE::IS_VEHICLE_DOOR_FULLY_OPEN(truck, REAR_DOOR) ? 1 : 0, hinge, floor, tall, tip,
        height, hits);
    if (hits < enough) {  // os raios não acharam a tampa aberta: vale a altura dela de pé
        if (!VEHICLE::IS_VEHICLE_DOOR_FULLY_OPEN(truck, REAR_DOOR) || (tall < 0.3f && !isPickup(truck))) return false;
        if (isPickup(truck)) tall = 0.3f;
        tip = hinge - tall;
        height = floor;
    }
    deck->rear = tip;
    deck->height = height;
    return true;
}
static void watchHitches();
static bool menuOpen() {
    const KeroseneApiV1* k = g_kerosene;
    return k && (k->get_state(k->context) & KEROSENE_STATE_MENU_OPEN);
}
// Quem escolhe na lista está atrás do caminhão. A tampa do Wastelander desceria nele: espera ele sair, até 15 s.
static bool waitAside(Vehicle truck, float rear, float reach) {
    const Vector3 place = at(truck);
    const ULONGLONG start = GetTickCount64();
    for (bool told = false; playerInLane(truck, rear, reach); told = true) {
        if (!told) say(true, T("vá para o lado: a tampa vai descer", "step aside: the tailgate is coming down"));
        WAIT(0);
        if (g_leaving || !g_enabled || !exists(truck) || ENTITY::IS_ENTITY_DEAD(player()) || length(at(truck) - place) > 0.35f || GetTickCount64() - start > 15000) return false;
        watchHitches();
    }
    return true;
}
static void openRamp(Vehicle truck, Deck deck, bool narrow) {
    if (ENTITY::GET_ENTITY_SPEED(truck) > STILL) return say(true, T("pare o caminhão primeiro", "stop the truck first"));
    g_ramp.narrow = narrow;  // dropRamp volta para a larga
    if (!narrow && !(g_floor.ready && g_floor.truck == truck)) refineEdge(truck, &deck);
    const float hinge = deck.rear;
    if (narrow) {
        if (laneBusy(truck, hinge, 4.0f, false)) {  // sem lugar para a rampa: só a tampa
            g_ramp.narrow = false;
            openOrShut(truck, true);
            g_refused = truck;
            return say(true, T("tampa aberta. Para a rampa de moto, feche a tampa, deixe 4 m livres atrás e abra de novo", "tailgate open. For the motorcycle ramp, close it, leave 4 m free behind and open it again"));
        }
        g_ramp.opening = true;
    }
    if (narrow || hasGate(truck)) {
        // A tampa também precisa de lugar: confere a faixa toda antes de abrir.
        if (!narrow && laneBusy(truck, hinge, 7.9f, false)) return say(true, T("sem espaço: deixe 9 m livres atrás do caminhão", "no room: leave 9 m free behind the truck"));
        if (!narrow && !isFlapOpen(truck) && !waitAside(truck, hinge, 2.5f)) {
            if (!g_leaving && g_enabled) say(true, T("a rampa não saiu: escolha de novo e vá para o lado", "no ramp: pick it again and step aside"));
            return;
        }
        g_ramp.truck = truck;
        g_ramp.hinge = g_ramp.rear = hinge;
        if (narrow) g_ramp.gate = true;  // na caminhonete, a tampa fecha junto
        Vector3 boot;
        if (hiddenIndex(truck) >= 0 && bootOf(truck, &boot)) showGate(truck, boot);
        if (g_leaving || !exists(truck)) return dropRamp("no truck");
        if (!openGate(truck, &deck)) {
            dropRamp("the tailgate didn't open");
            return say(true, T("a tampa não abriu: tente de novo", "the tailgate didn't open: try again"));
        }
        g_ramp.rear = deck.rear;
    }
    // No alto e sem colisão até estar pronta, para não empurrar o caminhão.
    Object sheet{};
    if (!spawnObject(narrow ? PLANK : SHEET, plus(at(truck), Vector3{0, 0, 30}), &sheet) || !exists(sheet)) {
        dropRamp("the game made no sheet");
        return say(true, T("o jogo não criou a rampa, tente de novo", "the game didn't make the ramp, try again"));
    }
    if (g_leaving) {  // descarregado enquanto o jogo criava
        erase(sheet);
        return;
    }
    g_ramp.sheet = sheet;
    g_ramp.truck = truck;
    g_ramp.ready = false;
    setSolid(false);
    for (int i = 0; narrow && i < 2; ++i) {
        Object plank{};
        const bool made = spawnObject(PLANK, plus(at(truck), Vector3{0, 0, 30}), &plank) && exists(plank);
        if (g_leaving) {
            if (made) erase(plank);
            return;
        }
        if (!made) continue;  // com menos tábuas a rampa ainda serve
        g_ramp.more[i] = plank;
        setSolid(false);
    }
    if (g_leaving || !exists(truck) || !sizeOf(sheet, &g_ramp.size) || sheetLength() < (narrow ? 2.0f : 3.0f)) return dropRamp("no size or no truck");
    const float reach = sheetLength();
    if (!findAngle(truck, deck, reach, &g_ramp.angle)) {
        dropRamp("no ground");
        return say(true, T("a rampa não alcança o chão aqui", "the ramp doesn't reach the ground here"));
    }
    if (g_ramp.angle > (narrow ? STEEPEST_NARROW : STEEPEST)) {
        dropRamp("too steep");
        return say(true, T("aqui a rampa ficaria íngreme demais", "the ramp would be too steep here"));
    }
    if (laneBusy(truck, deck.rear, reach, false) || pathBlocked(truck, deck, reach, g_ramp.angle)) {  // o jogador não conta: a rampa só firma quando ele sair
        dropRamp("no room");
        return say(true, narrow ? T("sem espaço para a rampa: a tampa ficou aberta", "no room for the ramp: the tailgate stays open") : T("sem espaço: deixe 7 m livres atrás da prancha", "no room: leave 7 m free behind the flatbed"));
    }
    g_ramp.rear = deck.rear;
    g_ramp.height = deck.height;
    g_ramp.truckAt = at(truck);
    g_ramp.truckFront = toWorld(truck, Vector3{0, 1, 0}) - toWorld(truck, Vector3{0, 0, 0});
    say(false, "ramp: 0x%016llX, sheet %.2f x %.2f x %.2f m, deck from %.2f to %.2f at %.2f, angle %.1f degrees", key64(truck), g_ramp.size.high.x - g_ramp.size.low.x, reach,
        g_ramp.size.high.z - g_ramp.size.low.z, deck.rear, deck.front, deck.height, g_ramp.angle * 180.0f / PI);
    if (!ENTITY::IS_ENTITY_A_MISSION_ENTITY(truck)) {
        ENTITY::SET_ENTITY_AS_MISSION_ENTITY(truck, TRUE, TRUE);
        g_ramp.kept = true;
    }
    lockTruck(g_lockWanted && !isDriven(truck));
    if (!animate(true)) {
        dropRamp("interrupted");
        return say(true, T("a rampa foi interrompida: tente de novo", "the ramp was interrupted: try again"));
    }
    // Firme com o jogador dentro dela, a chapa o jogaria longe: ela já aparece, e firma assim que ele sair de cima.
    for (bool told = false; playerInLane(truck, deck.rear, reach); told = true) {
        if (!told) say(true, T("rampa criada: saia de cima dela para firmar", "ramp made: step off it so it can set"));
        if (!wait() || ENTITY::IS_ENTITY_DEAD(player())) {
            dropRamp("interrupted while waiting");
            return say(true, T("a rampa foi interrompida: tente de novo", "the ramp was interrupted: try again"));
        }
        watchHitches();
    }
    if (laneBusy(truck, deck.rear, reach)) {
        dropRamp("someone came in");
        return say(true, T("alguém entrou no caminho: tente de novo", "someone got in the way: try again"));
    }
    setSolid(true);
    g_ramp.opening = false;
    g_ramp.ready = true;
    // Onde ela ficou de verdade, para conferir pelo registro.
    if (narrow) {
        say(false, "ramp: ready, for a motorcycle, %d planks", 1 + (exists(g_ramp.more[0]) ? 1 : 0) + (exists(g_ramp.more[1]) ? 1 : 0));
        return say(true, T("rampa de moto pronta: suba devagar", "motorcycle ramp ready: ride up slowly"));
    }
    const Box& b = g_ramp.size;
    const float x = (b.low.x + b.high.x) / 2;
    const Vector3 lip = toLocal(truck, toWorld(sheet, Vector3{x, b.high.y, b.high.z})), tip = toWorld(sheet, Vector3{x, b.low.y, b.low.z});
    float ground = tip.z;
    groundAt(tip, &ground);
    say(false, "ramp: ready, front edge off by %.2f %.2f %.2f, tip %.2f m above the ground", lip.x, lip.y - (deck.rear - GAP), lip.z - deck.height, tip.z - ground);
    say(true, T("rampa pronta: suba devagar", "ramp ready: drive up slowly"));
}
static void closeRamp() {
    if (rampBusy()) return say(true, T("tem um veículo na rampa: tire ele antes", "there is a vehicle on the ramp: move it first"));
    setSolid(false);
    g_ramp.ready = false;
    const bool whole = truckMoved() || animate(false);  // com o caminhão fora do lugar, ela não tem para onde deslizar
    dropRamp(whole ? "by the player" : "interrupted while closing");
    if (whole) say(true, T("rampa recolhida", "ramp put away"));
}
static void watchRamp() {
    static ULONGLONG next;
    if (!g_ramp.sheet.valid() || GetTickCount64() < next) return;
    next = GetTickCount64() + 100;
    if (!exists(g_ramp.sheet)) dropRamp("gone");
    else if (length(at(player()) - g_ramp.truckAt) > 80.0f) dropRamp("the player left");
    else if (!exists(g_ramp.truck) || length(at(g_ramp.truck) - g_ramp.truckAt) > FAR_AWAY) {
        if (!onSheet()) dropRamp("the truck is far from it");  // nunca debaixo de um carro
    } else {
        const Vehicle own = ownVehicle();
        const bool driving = exists(own) && (own == g_ramp.truck || trailerOf(own) == g_ramp.truck);
        const Vector3 gone = at(g_ramp.truck) - g_ramp.truckAt;
        if (driving && gone.x * g_ramp.truckFront.x + gone.y * g_ramp.truckFront.y + gone.z * g_ramp.truckFront.z < -0.35f && !onSheet()) return dropRamp("the truck is backing into it");
        if (driving || !g_lockWanted || isDriven(g_ramp.truck)) lockTruck(false);  // também com um motorista do jogo
        else if (ENTITY::GET_ENTITY_SPEED(g_ramp.truck) < 0.1f) lockTruck(true);
    }
}
// Uma tampa própria que chega ao chão: a dobradiça fica no fim do piso. O Wastelander tem uma curta, e ganha a rampa.
static bool ownGate(Vehicle v, const Deck& deck) {
    Vector3 boot;
    if (hasGate(v) || ghostGate(v)) return false;
    return isGroundGate(v) || (bootOf(v, &boot) && boot.y < deck.rear + 1.2f && boot.y > deck.rear - 2.5f);
}
// A prancha para a rampa: a mais perto. De dentro de um carro, alcança mais longe, porque ele espera atrás da rampa.
static bool nearestDeck(float reach, Vehicle* out, Deck* deck, bool forRamp = false) {
    if (exists(g_target)) {
        *out = g_target;
        return deckNow(g_target, deck);
    }
    struct Near {
        Vehicle v;
        float d;
    } list[60];
    Vehicle around[60];
    const Vector3 me = at(player());
    int found = 0;
    const int count = vehiclesNear(me, 30.0f, around, 60);
    for (int i = 0; i < count; ++i) {
        Box b;
        if (!boxOf(around[i], &b) || (b.high.y - b.low.y < 4.0f && !isPlatform(around[i])) || fabsf(toLocal(around[i], me).z) > 5.0f) continue;
        if (forRamp && (isPickup(around[i]) || isIn(NO_RAMP, modelOf(around[i])))) continue;
        const float d = distanceToBox(toLocal(around[i], me), b);
        if (d < reach) list[found++] = Near{around[i], d};
    }
    std::sort(list, list + found, [](const Near& a, const Near& b) { return a.d < b.d; });
    Vehicle own{};  // para a rampa, a que tem tampa própria só vale se não houver outra prancha
    for (int i = 0; i < found && i < 5; ++i) {
        if (!deckNow(list[i].v, deck)) continue;
        if (forRamp && ownGate(list[i].v, *deck)) {
            if (!own.valid()) own = list[i].v;
            continue;
        }
        *out = list[i].v;
        return true;
    }
    if (!own.valid() || !deckNow(own, deck)) return false;
    *out = own;
    return true;
}
static bool gateNear(Vehicle* out);
static void dropGhostGate(Vehicle v);
static void toggleRamp() {
    if (exists(g_ramp.sheet) && g_ramp.ready && (exists(g_target) ? g_target == g_ramp.truck : length(at(player()) - g_ramp.truckAt) < 25.0f)) return closeRamp();
    if (exists(g_ramp.sheet) && rampBusy()) return say(true, T("tem um veículo na outra rampa: tire ele antes", "there is a vehicle on the other ramp: move it first"));
    dropRamp("another one was asked for");
    Vehicle truck, gate;
    Deck deck;
    if (exists(g_target) && ghostGate(g_target)) {  // antes de medir: fechada, a tampa que não aparece esconde o piso
        const Vehicle asked = g_target;
        dropGhostGate(asked);
        if (g_leaving || !g_enabled || !exists(asked)) return;
    }
    const bool found = nearestDeck(inVehicle() ? 16.0f : 5.0f, &truck, &deck, true);
    if (found && !ownGate(truck, deck)) return openRamp(truck, deck, false);
    // Com a tampa em pé, a medida não vê o piso: a tampa perto já responde.
    if (!found && !(gateNear(&gate) && (isHauler(gate) || isPickup(gate) || isGroundGate(gate)))) return say(true, T("nenhuma prancha por perto", "no flatbed nearby"));
    say(true, T("esse tem tampa própria: escolha a tampa na lista", "this one has its own tailgate: pick the tailgate in the list"));
}

// ---------- O piso firme ----------
static int ridersOf(Vehicle carrier, Vehicle* out, int cap);
static void dropFloor(const char* why) {
    const bool had = g_floor.sheet.valid() || g_floor.frozen;
    const Vehicle truck = g_floor.truck;
    const bool kept = g_floor.kept;
    if (exists(g_floor.sheet)) {
        ENTITY::SET_ENTITY_COLLISION(g_floor.sheet, FALSE, FALSE, FALSE);  // antes de descongelar o caminhão, que ela atravessa
        ENTITY::FREEZE_ENTITY_POSITION(g_floor.sheet, TRUE);
        if (!erase(g_floor.sheet)) say(false, "floor: the game did not delete the sheet");
    }
    if (g_floor.frozen && exists(truck)) ENTITY::FREEZE_ENTITY_POSITION(truck, FALSE);
    g_floor.sheet = Object{};
    g_floor.truck = Vehicle{};
    g_floor.frozen = g_floor.ready = g_floor.kept = false;
    if (!had) return;
    say(false, "floor: removed, %s", why);
    if (truck.valid() && g_ramp.truck == truck) dropRamp("the floor under it went away");  // ela estava na altura do piso firme
    if (kept && exists(truck) && madeIndex(truck) < 0) {
        alignas(16) Entity copy = truck;
        ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(reinterpret_cast<Any>(&copy));
    }
}
static void placeFloor() {
    const Vehicle truck = g_floor.truck;
    const Vector3 zero = toWorld(truck, Vector3{0, 0, 0});
    Pose p;
    p.right = toWorld(truck, Vector3{1, 0, 0}) - zero;
    p.front = toWorld(truck, Vector3{0, 1, 0}) - zero;
    p.up = toWorld(truck, Vector3{0, 0, 1}) - zero;
    const Box& b = g_floor.size;
    const Vector3 off = plus(plus(times(p.right, (b.low.x + b.high.x) / 2), times(p.front, b.low.y)), times(p.up, b.high.z));
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(g_floor.sheet, toWorld(truck, Vector3{0, g_floor.deck.rear, g_floor.deck.height}) - off, FALSE, FALSE, FALSE, 0.0f);
    ENTITY::SET_ENTITY_ROTATION(g_floor.sheet, turnOf(p), 2, TRUE);
}
// O jogador em cima do piso ou encostado nele, pelo lado? A chapa firme o empurraria.
static bool playerAtFloor(Vehicle truck, const Deck& deck, float reach) {
    const Vector3 p = toLocal(truck, at(player()));
    return fabsf(p.x) < 1.8f && p.y > deck.rear - 0.5f && p.y < deck.rear + reach + 0.4f && fabsf(p.z - deck.height) < 1.6f;
}
// A pé, junto da cabine: vai entrar no caminhão. A chapa passa por dentro dela e atrapalharia.
static bool playerAtCab(Vehicle truck, const Deck& deck) {
    Box box;
    if (inVehicle() || !boxOf(truck, &box)) return false;
    const Vector3 p = toLocal(truck, at(player()));
    return p.y > deck.front + 0.8f && p.y < box.high.y + 1.0f && fabsf(p.x) < 2.4f && p.z < deck.height + 1.2f;
}
static bool isDriven(Vehicle truck) {  // também a carreta de um caminhão com motorista
    if (exists(VEHICLE::GET_PED_IN_VEHICLE_SEAT(truck, -1))) return true;
    Vehicle around[60];
    const int count = vehiclesNear(at(truck), SCAN_RADIUS, around, 60);
    for (int i = 0; i < count; ++i)
        if (!(around[i] == truck) && trailerOf(around[i]) == truck && exists(VEHICLE::GET_PED_IN_VEHICLE_SEAT(around[i], -1))) return true;
    return false;
}
static bool isHeld(Vehicle v);
// O piso firme com veículos já engatados em cima: só na altura em que todos eles foram engatados, senão a chapa entra em um deles
// e o jogo o lança quando ele for solto. Falso: não pode. *height só muda se houver algum.
static bool floorOfRiders(Vehicle truck, float* height);
static bool looseOn(Vehicle truck);  // um veículo em cima que não esteja engatado e sem colisão
static void watchFloor() {
    if (!g_floor.truck.valid()) return;
    const Vehicle truck = g_floor.truck;
    if (!exists(truck) || !exists(g_floor.sheet)) return dropFloor("something is gone");
    if (!g_floor.ready) return;
    // Os dois lados e a cada quadro: não se sabe se o jogo guarda isto.
    ENTITY::SET_ENTITY_NO_COLLISION_ENTITY(g_floor.sheet, truck, TRUE);
    ENTITY::SET_ENTITY_NO_COLLISION_ENTITY(truck, g_floor.sheet, TRUE);
    const Vehicle own = ownVehicle();
    const Vector3 me = toLocal(truck, at(player()));
    const char* why = nullptr;
    if (exists(own) && (own == truck || trailerOf(own) == truck)) why = "the player is driving it";
    else if (playerAtCab(truck, g_floor.deck)) why = "the player is at the cab";
    else if (length(at(truck) - g_floor.truckAt) > 0.15f) why = "the truck moved";
    else if (length(me) > 80.0f) why = "the player left";
    if (!why) return;
    Vehicle rider[8];
    bool loose = false;
    for (int i = 0, n = ridersOf(truck, rider, 8); i < n; ++i) loose = loose || !isHeld(rider[i]);
    dropFloor(why);
    say(true, loose ? T("tirei o piso firme, e o carro de cima não está engatado", "firm floor removed, and the car on top is not tied down") : T("tirei o piso firme", "firm floor removed"));
}
// Quanto o piso desenhado fica acima do medido, por modelo: vale até o jogo fechar.
static struct {
    uint64_t model;
    float over;
} g_levels[16];
static int g_levelCount;
static float* levelOf(uint64_t model, bool make) {
    for (int i = 0; i < g_levelCount; ++i)
        if (g_levels[i].model == model) return &g_levels[i].over;
    if (!make) return nullptr;
    const int i = g_levelCount < static_cast<int>(std::size(g_levels)) ? g_levelCount++ : 0;
    g_levels[i] = {model, 0.0f};
    return &g_levels[i].over;
}
// A altura do piso para cada tipo de raio: um deles pode ver o piso desenhado.
static void tellLayers(Vehicle truck, const Deck& deck) {
    Box box;
    if (!boxOf(truck, &box)) return;
    const float y = (deck.rear + deck.front) / 2;
    char text[220];
    int n = 0;
    text[0] = 0;
    for (const int flags : {1, 2, 4, 8, 16, 32, 64, 128, 256, 511}) {
        float z = 0;
        const int hit = probeDown(truck, 0.3f, y, box, flags, player(), &z);
        if (n < static_cast<int>(sizeof text) - 24) n += hit > 0 ? snprintf(text + n, sizeof text - n, " %d:%.2f", flags, z - box.low.z) : snprintf(text + n, sizeof text - n, " %d:%s", flags, hit < 0 ? "other" : "none");
    }
    say(false, "layers: 0x%016llX, height above the box's bottom by ray type%s", key64(truck), text);
}
static bool floorStop(Vehicle truck, const Vector3& place) {
    return g_leaving || !g_enabled || !exists(truck) || ENTITY::IS_ENTITY_DEAD(player()) || inVehicle() || length(at(truck) - place) > 0.15f;
}
static void toggleFloor() {
    if (g_floor.truck.valid()) {
        if (exists(g_floor.truck) && looseOn(g_floor.truck)) return say(true, T("engate ou tire o veículo de cima antes", "tie down or move the vehicle on top first"));
        if (exists(g_floor.truck) && exists(g_ramp.sheet) && g_ramp.truck == g_floor.truck && rampBusy())
            return say(true, T("tem um veículo na rampa: tire ele antes", "there is a vehicle on the ramp: move it first"));
        dropFloor("by the player");
        return say(true, T("tirei o piso firme", "firm floor removed"));
    }
    if (inVehicle()) return say(true, T("saia do veículo primeiro", "get out of the vehicle first"));
    Vehicle truck;
    Deck deck;
    if (!nearestDeck(5.0f, &truck, &deck)) return say(true, T("nenhuma prancha por perto", "no flatbed nearby"));
    if (isPickup(truck)) return say(true, T("o piso firme é só para caminhão e carreta", "the firm floor is only for trucks and trailers"));
    if (exists(g_ramp.sheet)) return say(true, T("recolha a rampa antes", "put the ramp away first"));
    if (ENTITY::GET_ENTITY_SPEED(truck) > 0.3f) return say(true, T("espere o caminhão parar", "wait for the truck to stop"));
    if (isDriven(truck)) return say(true, T("tem alguém dirigindo esse caminhão", "someone is driving this truck"));
    float kept = -100.0f;  // a altura em que os de cima foram engatados
    if (!floorOfRiders(truck, &kept)) return say(true, T("solte e tire o veículo de cima antes: ele não foi engatado no piso firme", "release and move the vehicle on top first: it was not tied down on the firm floor"));
    const bool loaded = kept > -50.0f;
    const float solid = deck.height;
    refineEdge(truck, &deck);
    deck.height = solid;
    tellLayers(truck, deck);
    const Vector3 place = at(truck), feet = toLocal(truck, at(player()));
    const uint64_t model = modelOf(truck);
    float* known = levelOf(model, false);
    if (!loaded && fabsf(feet.x) < 1.3f && feet.y > deck.rear && feet.y < deck.front + 0.4f && feet.z > solid + 0.6f && feet.z < solid + 1.8f) {
        // Em cima da prancha: a altura dela vem dos pés. Quanto o jogador tem dos pés ao meio é medido no chão, quando ele descer.
        say(true, T("agora desça por trás e fique parado no chão", "now get down at the back and stand still on the ground"));
        const ULONGLONG start = GetTickCount64();
        ULONGLONG still = start;
        float tall = 0, last = 0;
        while (tall == 0) {
            WAIT(0);
            if (floorStop(truck, place) || GetTickCount64() - start > 30000) {
                if (!g_leaving && g_enabled) say(true, T("não medi o piso: tente de novo", "didn't measure the floor: try again"));
                return;
            }
            watchHitches();
            const Vector3 me = at(player());
            if (playerAtFloor(truck, deck, deck.front - deck.rear) || fabsf(me.z - last) > 0.01f) {
                last = me.z;
                still = GetTickCount64();
                continue;
            }
            float ground = 0;
            if (GetTickCount64() - still > 400 && groundAt(me, &ground) && me.z - ground > 0.7f && me.z - ground < 1.3f) tall = me.z - ground;
        }
        const float over = feet.z - tall - solid;
        say(false, "floor: 0x%016llX, feet %.3f above the measured floor, player %.3f tall to the middle", static_cast<unsigned long long>(model), over, tall);
        known = levelOf(model, true);
        *known = std::clamp(over, 0.0f, 0.45f);
    }
    if (!known && !loaded) return say(true, T("suba na prancha, fique parado e escolha de novo: a altura vem dos seus pés", "stand still on the flatbed and pick it again: the height comes from your feet"));
    Object sheet{};
    if (!spawnObject(SHEET, plus(at(truck), Vector3{0, 0, 30}), &sheet) || !exists(sheet)) return say(true, T("o jogo não criou o piso, tente de novo", "the game didn't make the floor, try again"));
    g_floor.sheet = sheet;
    g_floor.truck = truck;
    g_floor.ready = false;
    if (floorStop(truck, place)) {
        dropFloor("interrupted while the game made the sheet");
        if (!g_leaving && g_enabled) say(true, T("não pus o piso: tente de novo", "didn't put the floor: try again"));
        return;
    }
    ENTITY::SET_ENTITY_COLLISION(sheet, FALSE, FALSE, FALSE);
    ENTITY::FREEZE_ENTITY_POSITION(sheet, TRUE);
    ENTITY::SET_ENTITY_VISIBLE(sheet, FALSE);
    const float reach = sizeOf(sheet, &g_floor.size) ? g_floor.size.high.y - g_floor.size.low.y : 0.0f;
    if (reach < 3.0f || deck.front - deck.rear > reach + 0.3f) {
        dropFloor("the flatbed is longer than the sheet");
        return say(true, T("essa prancha é comprida demais para o piso firme", "this flatbed is too long for the firm floor"));
    }
    deck.height = loaded ? kept : solid + *known;
    const ULONGLONG start = GetTickCount64();
    for (bool told = false; playerAtFloor(truck, deck, reach) || playerAtCab(truck, deck);) {
        if (!told) say(true, T("vá para trás do caminhão", "go behind the truck"));
        told = true;
        WAIT(0);
        if (floorStop(truck, place) || GetTickCount64() - start > 20000) {
            dropFloor("interrupted");
            if (!g_leaving && g_enabled) say(true, T("não pus o piso: tente de novo", "didn't put the floor: try again"));
            return;
        }
        watchHitches();
    }
    float again = -100.0f;  // os de cima podem ter mudado durante a espera
    if (!exists(sheet) || !exists(truck) || !floorOfRiders(truck, &again) || fabsf(again - kept) > 0.001f || isDriven(truck)) {
        dropFloor("someone got there first");
        return say(true, T("não pus o piso: tente de novo", "didn't put the floor: try again"));
    }
    g_floor.deck = deck;
    g_floor.solid = solid;
    g_floor.truckAt = at(truck);
    if (!ENTITY::IS_ENTITY_A_MISSION_ENTITY(truck)) {
        ENTITY::SET_ENTITY_AS_MISSION_ENTITY(truck, TRUE, TRUE);
        g_floor.kept = true;
    }
    ENTITY::FREEZE_ENTITY_POSITION(truck, TRUE);
    g_floor.frozen = true;
    placeFloor();
    ENTITY::SET_ENTITY_NO_COLLISION_ENTITY(sheet, truck, TRUE);
    ENTITY::SET_ENTITY_NO_COLLISION_ENTITY(truck, sheet, TRUE);
    ENTITY::SET_ENTITY_COLLISION(sheet, TRUE, TRUE, FALSE);
    ENTITY::FREEZE_ENTITY_POSITION(sheet, TRUE);
    g_floor.ready = true;
    forgetDeck(truck);
    const Box& b = g_floor.size;
    const Vector3 lip = toLocal(truck, toWorld(sheet, Vector3{(b.low.x + b.high.x) / 2, b.low.y, b.high.z}));
    say(false, "floor: ready on 0x%016llX, %.3f above the measured %.3f, from %.2f to %.2f, off by %.3f %.3f %.3f", key64(truck), deck.height - solid, solid, deck.rear, deck.front, lip.x, lip.y - deck.rear, lip.z - deck.height);
    if (loaded) return say(true, T("piso firme pronto: solte o carro, crie a rampa e desça", "firm floor ready: release the car, make the ramp and drive down"));
    say(true, T("piso firme pronto: crie a rampa, suba o carro e engate antes de dirigir", "firm floor ready: make the ramp, drive the car up and tie it down before driving"));
}
static void moveFloor(float by) {
    if (!g_floor.ready || !exists(g_floor.truck) || !exists(g_floor.sheet)) return say(true, T("ponha o piso firme antes", "put the firm floor first"));
    if (g_ramp.truck == g_floor.truck && exists(g_ramp.sheet)) return say(true, T("recolha a rampa antes", "put the ramp away first"));
    Vehicle rider[1];
    if (ridersOf(g_floor.truck, rider, 1) > 0) return say(true, T("tire o veículo de cima antes", "move the vehicle off it first"));
    if (!inVehicle() && playerAtFloor(g_floor.truck, g_floor.deck, g_floor.size.high.y - g_floor.size.low.y)) return say(true, T("afaste-se um pouco do caminhão", "step away from the truck a little"));
    const float over = std::clamp(g_floor.deck.height - g_floor.solid + by, -0.10f, 0.60f);
    g_floor.deck.height = g_floor.solid + over;
    *levelOf(modelOf(g_floor.truck), true) = over;
    placeFloor();
    say(false, "floor: now %.3f above the measured floor of 0x%016llX", over, key64(g_floor.truck));
    say(true, T("piso firme a %.0f cm do medido", "firm floor %.0f cm above the measured one"), over * 100);
}

// ---------- A carroceria: peças do veículo ----------
static bool isPart(const uint32_t* list, int count, uint32_t part) { return std::binary_search(list, list + count, part); }
static bool isBed(uint32_t p) { return isPart(BED_PARTS, static_cast<int>(std::size(BED_PARTS)), p); }
static uint32_t bedKey(Vehicle v) {
    uint32_t id[256] = {}, key = 0;
    const int count = std::clamp(getVehicleParts(v, id, 256), 0, 256);
    for (int i = 0; i < count; ++i)
        if (isBed(id[i])) key += id[i] * 2654435761u;  // a ordem não importa
    return key;
}
static bool isCargo(uint32_t p) { return isPart(CARGO_PARTS, static_cast<int>(std::size(CARGO_PARTS)), p); }
struct Parts {
    uint32_t id[256];
    int count = 0;
    bool has(uint32_t p) const { return std::find(id, id + count, p) != id + count; }
};
static Parts partsOf(Vehicle v) {
    Parts p;
    p.count = std::clamp(getVehicleParts(v, p.id, 256), 0, 256);
    return p;
}
// Prancha com a peça de tampa de outra carroceria junto: a tampa não aparece, mas o jogo diz que ela existe e ela barra o carro.
static uint32_t ghostParts(Vehicle v, uint32_t* bed) {
    const uint64_t model = modelOf(v);
    const uint32_t gate = model == 0x2E5F37F8732E594Full ? 0xA79AC7F1u : model == 0xB1AABBE379E6C06Bull ? 0xCD7864FAu : 0u;  // mule, benson
    if (!gate) return 0;
    const Parts p = partsOf(v);
    if (!p.has(gate)) return 0;
    for (const Carrier& c : CARRIERS)
        for (int i = 0; c.model == model && i < c.bodyCount; ++i)
            if (c.bodies[i].first != gate && p.has(c.bodies[i].first)) {
                *bed = c.bodies[i].first;
                return gate;
            }
    return 0;
}
static bool isLoaded(Vehicle v);
static bool ghostGate(Vehicle v) {
    uint32_t bed = 0;
    return ghostParts(v, &bed) != 0 && !isLoaded(v);  // com um carro em cima vale a tampa: é por ela que ele sai
}
static bool waitPart(Vehicle v, uint32_t part);
static void dropGhostGate(Vehicle v) {
    uint32_t bed = 0;
    const uint32_t gate = ghostParts(v, &bed);
    if (!gate || isLoaded(v)) return;  // com um veículo em cima, a carroceria não muda
    removeVehiclePart(v, gate);
    WAIT(300);
    if (g_leaving || !exists(v)) return;
    if (!partsOf(v).has(bed)) {  // a prancha saiu junto
        addVehiclePart(v, bed);
        waitPart(v, bed);
        if (g_leaving || !exists(v)) return;
    }
    if (const int i = hiddenIndex(v); i >= 0) g_hidden[i].v = Vehicle{};
    noteOpen(v, false);
    forgetDeck(v);
    say(false, "ghost tailgate: %08X off 0x%016llX, flatbed %08X there %d", gate, key64(v), bed, partsOf(v).has(bed) ? 1 : 0);
}
static void bedNames(const Parts& p, char* out, size_t size) {
    int n = snprintf(out, size, "beds");
    int beds = 0;
    for (int i = 0; i < p.count && n < static_cast<int>(size) - 10; ++i)
        if (isBed(p.id[i])) {
            n += snprintf(out + n, size - n, " %08X", p.id[i]);
            ++beds;
        }
    if (beds == 0) snprintf(out + n, size - n, " none");
}
static const ModelParts* modelParts(uint64_t model) {
    for (const ModelParts& m : MODELS)
        if (m.model == model) return &m;
    return nullptr;
}
// Deixa o veículo com as peças pedidas, sem carga. Uma peça nova já tira a que estava no lugar dela.
static void dress(Vehicle v, const uint32_t* want, int count) {
    const Parts now = partsOf(v);
    int changes = 0;
    for (int i = 0; i < count; ++i)
        if (!isCargo(want[i]) && !now.has(want[i])) {
            addVehiclePart(v, want[i]);
            if (++changes % 20 == 0) WAIT(0);
            if (g_leaving || !exists(v)) return;
        }
    const Parts after = partsOf(v);
    for (int i = 0; i < after.count; ++i)
        if (isCargo(after.id[i]) || std::find(want, want + count, after.id[i]) == want + count) {
            removeVehiclePart(v, after.id[i]);
            if (++changes % 20 == 0) WAIT(0);
            if (g_leaving || !exists(v)) return;
        }
}
// Os veículos guardados, um por modelo: as pranchas que saíram na página de testes e os que o jogador escolheu.
static struct Learned {
    uint64_t model;
    bool flat;    // medido como prancha ao guardar
    bool chosen;  // escolhido pelo jogador: uma prancha achada depois não toma o lugar dele
    Parts parts;
} g_learned[24];
static uint64_t g_lastSaved;
static wchar_t g_saves[MAX_PATH];  // CarTransport-vehicles.txt, ao lado do mod
static void writeSaves() {
    if (!g_saves[0]) return;
    FILE* f = nullptr;
    if (_wfopen_s(&f, g_saves, L"w") != 0 || !f) return say(false, "could not write the saved vehicles");
    for (const Learned& l : g_learned) {
        if (l.model == 0) continue;
        fprintf(f, "%016llX %d %d %d", static_cast<unsigned long long>(l.model), l.flat ? 1 : 0, !l.chosen ? 0 : l.model == g_lastSaved ? 2 : 1, l.parts.count);  // 2: o último
        for (int i = 0; i < l.parts.count; ++i) fprintf(f, " %08X", l.parts.id[i]);
        fputc('\n', f);
    }
    fclose(f);
}
static void readSaves() {
    FILE* f = nullptr;
    if (!g_saves[0] || _wfopen_s(&f, g_saves, L"r") != 0 || !f) return;
    for (Learned& l : g_learned) {
        unsigned long long model = 0;
        int flat = 0, chosen = 0, count = 0;
        if (fscanf_s(f, "%llx %d %d %d", &model, &flat, &chosen, &count) != 4 || model == 0 || count < 1 || count > 256) break;
        int got = 0;
        for (; got < count; ++got) {
            unsigned int part = 0;
            if (fscanf_s(f, "%x", &part) != 1) break;
            l.parts.id[got] = part;
        }
        if (got < count) break;  // arquivo cortado: fica com os que vieram antes
        l.model = model;
        l.flat = flat != 0;
        l.chosen = chosen != 0;
        l.parts.count = count;
        if (chosen == 2) g_lastSaved = model;
    }
    fclose(f);
}
static Learned* learned(uint64_t model, bool make) {
    for (Learned& l : g_learned)
        if (l.model == model) return &l;
    if (make)
        for (Learned& l : g_learned)
            if (l.model == 0) {
                l.model = model;
                return &l;
            }
    return nullptr;
}
static void dropSpare() {
    if (g_spare.valid()) erase(g_spare);
    g_spare = Vehicle{};
}
// Um veículo novo já no chão, solto. No alto e congelado, os raios da medida não o acham (visto em 25/12/2026).
static bool makeOnGround(uint64_t model, const Vector3& where, float heading) {
    float ground = 0;
    if (!groundAt(where, &ground)) return false;
    Vehicle v{};
    if (!spawnVehicle(model, Vector3{where.x, where.y, ground + 1.4f}, heading, &v) || !exists(v)) return false;
    g_spare = v;
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(v, TRUE, TRUE);
    Box b;
    if (boxOf(v, &b)) ENTITY::SET_ENTITY_COORDS_NO_OFFSET(v, Vector3{where.x, where.y, ground - b.low.z + 0.1f}, FALSE, FALSE, FALSE, 0.0f);
    VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(v, FALSE, 0, FALSE);
    return !g_leaving;
}

// ---------- Limpar: tira a carga do próprio caminhão ----------
struct Things {
    Entity e[80];
    int count = 0, foreign = 0;  // foreign: quantos deles são de missão ou de outro mod
};
// Um carro já apareceu na lista de objetos do jogo: o que estiver na de veículos ou na de pessoas nunca é carga.
static bool isAlive(Entity e) {
    static Entity known[1200];
    static int count;
    static ULONGLONG until;
    if (GetTickCount64() >= until) {
        until = GetTickCount64() + 100;
        count = std::clamp(worldGetAll(VH_WORLD_VEHICLES, known, 800), 0, 800);
        count += std::clamp(worldGetAll(VH_WORLD_PEDS, known + count, 1200 - count), 0, 1200 - count);
    }
    return std::find(known, known + count, e) != known + count;
}
// Os que o jogo se recusou a apagar: ficam invisíveis e sem colisão, e não contam mais como carga.
static Entity g_unseen[40];
static bool isUnseen(Entity e) { return std::find(std::begin(g_unseen), std::end(g_unseen), e) != std::end(g_unseen); }
// OVER: até que altura do piso pode estar a base de um objeto que não está preso no caminhão. ONLY_TIED: nenhum solto vale.
// A lista e a busca do jogo trazem também o cenário, como uma placa ou uma luminária por cima: neles o solto tem de estar no piso.
static const float ANY_HEIGHT = 100.0f, ON_FLOOR = 0.6f, ONLY_TIED = -100.0f;
// Nulo: entrou na lista. Senão, por que não: no Limpar, o motivo vai para o registro.
// BEHIND: quanto atrás do fim medido do piso um solto ainda vale.
static const char* whyNot(Things* t, Entity e, Vehicle truck, const Deck& deck, float over, float behind) {
    if (!exists(e)) return "gone";
    if (e == truck || isRampPiece(e)) return "ours";
    if (std::find(t->e, t->e + t->count, e) != t->e + t->count) return "already in";
    if (isUnseen(e)) return "hidden before";
    if (ENTITY::IS_ENTITY_A_VEHICLE(e) || ENTITY::IS_ENTITY_A_PED(e) || isAlive(e)) return "a vehicle or a person";
    if (!ENTITY::IS_ENTITY_AN_OBJECT(e)) return "not an object";
    if (t->count >= static_cast<int>(std::size(t->e))) return "too many";
    Box b, body;
    if (!boxOf(truck, &body)) return "the truck has no size";
    if (!sizeOf(e, &b)) {
        if (b.high.x - b.low.x > 14.0f || b.high.y - b.low.y > 14.0f || b.high.z - b.low.z > 14.0f) return "too big";
        if (!ENTITY::IS_ENTITY_VISIBLE(e)) return "no size and not seen";
        b = Box{Vector3{-0.05f, -0.05f, -0.05f}, Vector3{0.05f, 0.05f, 0.05f}};  // sem medida: vale o lugar dele (2.2.0 descartava)
    }
    const Vector3 middle = toLocal(truck, toWorld(e, times(plus(b.low, b.high), 0.5f)));
    if (ENTITY::IS_ENTITY_ATTACHED_TO_ENTITY(e, truck)) {  // preso no caminhão: é carga, onde quer que esteja nele
        if (middle.y < fminf(body.low.y, deck.rear) - 1.5f || middle.y > body.high.y + 0.5f || middle.z < body.low.z + 0.3f) return "tied, but outside the body";
    } else {
        if (middle.x < body.low.x - 0.3f || middle.x > body.high.x + 0.3f || middle.y < deck.rear - behind || middle.y > deck.front + 1.0f) return "beside the deck";
        if (middle.z < deck.height - 0.1f || middle.z > deck.height + 3.5f) return "below or far above the deck";
        if (b.high.x - b.low.x > 14.0f || b.high.y - b.low.y > 14.0f) return "too big";  // uma cobertura, não uma carga
        float base = 1000.0f;
        for (int i = 0; i < 8; ++i)
            base = fminf(base, toLocal(truck, toWorld(e, Vector3{i & 1 ? b.high.x : b.low.x, i & 2 ? b.high.y : b.low.y, i & 4 ? b.high.z : b.low.z})).z);
        if (base > deck.height + over) return over < 0 ? "loose" : "not on the floor";
        if (ENTITY::IS_ENTITY_ATTACHED(e)) {
            const Entity on = ENTITY::GET_ENTITY_ATTACHED_TO(e);
            if (exists(on) && (ENTITY::IS_ENTITY_A_PED(on) || ENTITY::IS_ENTITY_A_VEHICLE(on))) return "held by someone else";  // na mão de alguém ou em um carro
        } else if (base < deck.height - 0.3f) return "standing on the ground";  // ao lado ou atrás, é do cenário
    }
    if (ENTITY::IS_ENTITY_A_MISSION_ENTITY(e) && !isOurProp(e)) ++t->foreign;
    t->e[t->count++] = e;
    return nullptr;
}
static int g_tellLeft;  // quantos motivos ainda cabem no registro
static void addThing(Things* t, Entity e, Vehicle truck, const Deck& deck, float over = ANY_HEIGHT, float behind = 1.0f) {
    const char* why = whyNot(t, e, truck, deck, over, behind);
    if (!why || g_tellLeft <= 0 || e == truck || strcmp(why, "already in") == 0) return;
    --g_tellLeft;
    if (!exists(e)) return say(false, "clear: left one out: %s", why);
    const Vector3 p = toLocal(truck, at(e));
    say(false, "clear: left out 0x%016llX at %.2f %.2f %.2f, tied to the truck %d, tied %d, seen %d: %s", key64(e), p.x, p.y, p.z, ENTITY::IS_ENTITY_ATTACHED_TO_ENTITY(e, truck) ? 1 : 0,
        ENTITY::IS_ENTITY_ATTACHED(e) ? 1 : 0, ENTITY::IS_ENTITY_VISIBLE(e) ? 1 : 0, why);
}
// Uma lista do jogo, que FILL enche: cada objeto dela passa pela mesma conferência dos outros. Não depende de colisão.
template <typename Fill>
static int addFromGame(Things* t, Vehicle truck, const Deck& deck, float over, Fill fill) {
    const int set = ITEMSET::CREATE_ITEMSET(TRUE);
    if (!ITEMSET::IS_ITEMSET_VALID(set)) return 0;
    fill(set);
    const int size = std::clamp(ITEMSET::GET_ITEMSET_SIZE(set), 0, 200);
    for (int i = 0; i < size; ++i) addThing(t, MISC::_GET_OBJECT_FROM_INDEXED_ITEM(ITEMSET::GET_INDEXED_ITEM_IN_ITEMSET(i, set)), truck, deck, over);
    ITEMSET::DESTROY_ITEMSET(set);
    return size;
}
// A carga que o jogo põe em um caminhão é um conjunto dele. No Mule, as caixas não tinham colisão, e os raios não as viam (2.1.2).
// Só os índices 2 e 3 responderam no jogo. Com TELL, conta no registro o que achou.
static void addLoadSets(Things* t, Vehicle truck, const Deck& deck, bool tell) {
    Entity before{};
    for (const int index : {2, 3}) {
        const Entity load = PROPSET::_GET_VEHICLE_PROP_SET(truck, index);
        if (!load.valid() || load == truck || load == before) continue;
        before = load;
        if (tell) say(false, "clear: load set %d found, asking for what is in it", index);  // antes de uma função nunca usada: se o jogo fechar, foi nela
        const int had = t->count, size = addFromGame(t, truck, deck, ANY_HEIGHT, [&](int set) { PROPSET::_GET_ENTITIES_FROM_PROP_SET(load, set, 0, FALSE, FALSE); });
        if (tell) say(false, "clear: load set %d has %d things, %d of them on the deck and new", index, size, t->count - had);
    }
}
// As caixas que nascem com o caminhão não têm colisão e ficam fora das listas, que só trazem o que já tem identificação de script
// (59 de 7388 objetos, na 2.2.0). Pelo modelo, o jogo acha qualquer um: primeiro no caminhão todo, e onde houver, de ponto em ponto.
static Object closestOf(const Vector3& place, float radius, uint64_t model) {
    for (const BOOL ofMission : {FALSE, TRUE}) {
        const Object o = vh::invoke<Object>(0xB6C9BC961EBC05DDull, place, radius, model, FALSE, ofMission, FALSE);  // o modelo inteiro, de 64 bits
        if (exists(o) && key64(o) == model) return o;
    }
    return Object{};
}
static const int LOADS = static_cast<int>(std::size(LOAD_MODELS));
static int g_untried = LOADS;  // quantos modelos faltam para uma volta completa sem achar nada
// BUDGET: quantos ms pode gastar. O que faltar sai na próxima vez, a partir de onde parou.
static void addKnown(Things* t, Vehicle truck, const Deck& deck, bool tell, ULONGLONG budget) {
    static int next;
    Box body;
    if (!boxOf(truck, &body)) return;
    const float low = fminf(deck.rear, body.low.y) - 1.6f, high = fmaxf(deck.front, low + 1.0f), z = deck.height + 0.6f;  // na Iota, a prancha passa 1,5 m da medida e da caixa do modelo
    const Vector3 middle = toWorld(truck, Vector3{0, (low + high) / 2, z});
    const ULONGLONG start = GetTickCount64();
    const int had = t->count;
    int kinds = 0, tried = 0;
    while (tried < LOADS && GetTickCount64() - start <= budget) {
        const uint64_t model = LOAD_MODELS[next];
        next = (next + 1) % LOADS;
        ++tried;
        if (!exists(closestOf(middle, (high - low) / 2 + 2.0f, model))) continue;
        ++kinds;
        const int before = t->count;
        g_tellLeft = tell ? 3 : 0;
        for (float y = low + 0.3f; y < high + 0.4f; y += 0.8f)
            for (const float x : {-0.7f, 0.7f}) {
                const Object o = closestOf(toWorld(truck, Vector3{x, y, z}), 1.5f, model);
                if (exists(o)) addThing(t, o, truck, deck, 2.5f, deck.rear - low);  // mais alto do que isso, é prateleira ou doca
            }
        g_tellLeft = 0;
        if (tell) say(false, "clear: model 0x%016llX is near, %d of it on the deck", static_cast<unsigned long long>(model), t->count - before);
    }
    g_untried = t->count > had ? LOADS : std::max(0, g_untried - tried);
    if (tell) say(false, "clear: %d of %d known models near, %d things on the deck, %llu ms", kinds, tried, t->count - had, GetTickCount64() - start);
}
// Os objetos em cima do piso: os do conjunto de carga, os da lista do ViceHook, os que o jogo diz estar perto e os que um raio acha.
static Things thingsOn(Vehicle truck, const Deck& deck, bool tell = false, bool tiedOnly = false, ULONGLONG budget = 60) {
    Things t;
    addLoadSets(&t, truck, deck, tell);
    const int fromSets = t.count;
    static Entity all[3000];
    const int count = std::min(worldGetAll(VH_WORLD_OBJECTS, all, 3000), 3000);
    const Vector3 here = at(truck);
    for (int i = 0; i < count; ++i)
        if (ENTITY::DOES_ENTITY_EXIST(all[i]) && length(at(all[i]) - here) < 16.0f) addThing(&t, all[i], truck, deck, tiedOnly ? ONLY_TIED : ON_FLOOR);
    const int fromList = t.count;
    g_tellLeft = tell ? 40 : 0;  // só os que o jogo diz estar perto: a lista inteira traz a rua
    const int close = addFromGame(&t, truck, deck, tiedOnly ? ONLY_TIED : ON_FLOOR, [&](int set) { ENTITY::_GET_ENTITIES_NEAR_POINT(here, 9.0f, set, 3); });
    g_tellLeft = 0;
    const int fromGame = t.count;
    if (!tiedOnly) addKnown(&t, truck, deck, tell, budget);
    const int fromModels = t.count;
    for (float y = deck.rear + 0.1f; y < deck.front; y += 0.35f)
        for (const float x : {-1.1f, -0.55f, 0.0f, 0.55f, 1.1f}) {
            const int probe = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(toWorld(truck, Vector3{x, y, deck.height + 3.0f}), toWorld(truck, Vector3{x, y, deck.height + 0.02f}), 511, player(), 7);
            alignas(16) int hit[4] = {};
            alignas(16) float end[4] = {}, normal[4] = {};
            alignas(16) Entity what{};
            SHAPETEST::GET_SHAPE_TEST_RESULT(probe, reinterpret_cast<Any>(hit), reinterpret_cast<Any>(end), reinterpret_cast<Any>(normal), reinterpret_cast<Any>(&what), FALSE);
            if ((hit[0] & 0xFF) != 0) addThing(&t, what, truck, deck, tiedOnly ? ONLY_TIED : ANY_HEIGHT);
        }
    if (tell) say(false, "clear: found %d by load set, %d by list, %d by the game (%d near), %d by model, %d by rays", fromSets, fromList - fromSets, fromGame - fromList, close, fromModels - fromGame, t.count - fromModels);
    return t;
}
// Coisas pequenas, como latas, passam entre os raios de cima: varre rente ao piso, dos dois lados.
static void smallThings(Vehicle truck, const Deck& deck, Things* t) {
    int cast = 0, odd = 0;
    for (const float up : {0.04f, 0.12f, 0.20f, 0.28f, 0.36f})  // no Mule, o piso desenhado fica acima do sólido
        for (float y = deck.rear + 0.03f; y < deck.front; y += 0.05f)
            for (const float side : {-1.0f, 1.0f}) {
                if (++cast % 200 == 0) {
                    WAIT(0);
                    if (g_leaving || !exists(truck)) return;
                }
                const int probe = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(toWorld(truck, Vector3{side * 1.1f, y, deck.height + up}),
                                                                                              toWorld(truck, Vector3{side * -1.1f, y, deck.height + up}), 511, player(), 7);
                alignas(16) int hit[4] = {};
                alignas(16) float end[4] = {}, normal[4] = {};
                alignas(16) Entity what{};
                SHAPETEST::GET_SHAPE_TEST_RESULT(probe, reinterpret_cast<Any>(hit), reinterpret_cast<Any>(end), reinterpret_cast<Any>(normal), reinterpret_cast<Any>(&what), FALSE);
                if ((hit[0] & 0xFF) == 0 || what == truck) continue;
                const int had = t->count;
                addThing(t, what, truck, deck);
                if (t->count == had && std::find(t->e, t->e + t->count, what) == t->e + t->count) ++odd;
            }
    if (odd) say(false, "clear: %d low rays hit something that can't be removed", odd);
}
// Apaga os objetos. Um preso no caminhão pode levar um instante para sumir (na carreta, 2 foram dados como recusados e já não estavam lá).
// O que o jogo não apagar de jeito nenhum fica invisível e sem colisão: conta como tirado e também em *hidden.
static void removeThings(const Things& t, int* removed, int* hidden) {
    bool left = false;
    for (int i = 0; i < t.count; ++i) {
        say(false, "clear: removing object 0x%016llX, attached %d", key64(t.e[i]), ENTITY::IS_ENTITY_ATTACHED(t.e[i]) ? 1 : 0);
        left = !erase(t.e[i]) || left;
    }
    for (int pass = 0; left && pass < 3; ++pass) {
        WAIT(100);
        if (g_leaving) return;
        left = false;
        for (int i = 0; i < t.count; ++i) {
            if (pass == 1 && exists(t.e[i])) ENTITY::DETACH_ENTITY(t.e[i], FALSE, FALSE);
            left = !erase(t.e[i]) || left;
        }
    }
    static int next;
    for (int i = 0; i < t.count; ++i) {
        ++*removed;
        if (!exists(t.e[i])) continue;
        ++*hidden;
        g_unseen[next++ % static_cast<int>(std::size(g_unseen))] = t.e[i];
        ENTITY::SET_ENTITY_VISIBLE(t.e[i], FALSE);
        ENTITY::SET_ENTITY_COLLISION(t.e[i], FALSE, FALSE, FALSE);
        say(false, "clear: the game kept 0x%016llX, hidden instead", key64(t.e[i]));
        alignas(16) Entity copy = t.e[i];  // erase o marcou como de missão: o jogo pode recolher
        ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(reinterpret_cast<Any>(&copy));
    }
}
static int cargoParts(Vehicle truck) {
    const Parts p = partsOf(truck);
    return static_cast<int>(std::count_if(p.id, p.id + p.count, isCargo));
}
static int removeCargoParts(Vehicle truck) {
    const Parts p = partsOf(truck);
    int removed = 0;
    for (int i = 0; i < p.count; ++i)
        if (isCargo(p.id[i])) {
            say(false, "clear: removing cargo part %08X", p.id[i]);
            removeVehiclePart(truck, p.id[i]);
            ++removed;
        }
    return removed;
}
static bool sweep(Vehicle truck, const Deck& deck, bool allowed, int* removed, int* hidden) {
    for (int pass = 0, empty = 0; pass < 10; ++pass) {
        WAIT(150);  // o que se soltou só aparece para os raios um pouco depois
        if (g_leaving || !exists(truck) || ENTITY::GET_ENTITY_SPEED(truck) > STILL) return false;
        Things t = thingsOn(truck, deck);
        if (t.count == 0) smallThings(truck, deck, &t);
        if (g_leaving || !exists(truck) || ENTITY::GET_ENTITY_SPEED(truck) > STILL) return false;
        if (t.foreign > 0 && !allowed) return false;  // de missão ou de outro mod, sem confirmação: deixa
        // Primeiro os objetos, depois a peça: sem a peça, o jogo pode perder o conjunto e deixar as caixas na tela.
        removeThings(t, removed, hidden);
        if (g_leaving || !exists(truck)) return false;
        if (t.count > 0 || empty > 0) removeCargoParts(truck);  // na primeira vez sem nada, espera: os objetos podem estar chegando
        if (t.count == 0 && ++empty >= 2 && g_untried == 0) return cargoParts(truck) == 0;
        if (t.count == 0) WAIT(700);  // as que o jogo põe um pouco depois
        if (t.count > 0) empty = 0;
    }
    return false;
}
// A carga pode aparecer segundos depois de o caminhão ficar limpo: confere mais um pouco, sem parar o jogo.
static struct {
    Vehicle v;
    Vector3 place;
    Deck deck{};
    bool allowed = false;
    int bare = 0;  // conferências seguidas sem objeto nenhum
    ULONGLONG until = 0, next = 0;
} g_cleared;
static void keepClear(Vehicle v, const Deck& deck, bool allowed) {
    g_cleared.v = v;
    g_cleared.place = at(v);
    g_cleared.deck = deck;
    g_cleared.allowed = allowed;
    g_cleared.bare = 0;
    g_untried = LOADS;
    g_cleared.next = GetTickCount64() + 700;
    g_cleared.until = GetTickCount64() + 10000;
}
static void watchCleared() {
    const ULONGLONG now = GetTickCount64();
    if (!g_cleared.v.valid() || now < g_cleared.next) return;
    g_cleared.next = now + 700;
    if (now > g_cleared.until || !exists(g_cleared.v) || ENTITY::GET_ENTITY_SPEED(g_cleared.v) > STILL || length(at(g_cleared.v) - g_cleared.place) > 0.5f) {  // andando, a área passaria pelo cenário
        g_cleared.v = Vehicle{};
        return;
    }
    const Things t = thingsOn(g_cleared.v, g_cleared.deck, false, false, 8);  // de 700 em 700 ms, sem engasgar o jogo
    if (t.foreign > 0 && !g_cleared.allowed) return;
    int removed = 0, hidden = 0;
    removeThings(t, &removed, &hidden);
    if (g_leaving || !exists(g_cleared.v)) return;
    g_cleared.bare = t.count > 0 ? 0 : g_cleared.bare + (g_untried == 0 ? 1 : 0);
    if (t.count > 0 || g_cleared.bare > 2) removed += removeCargoParts(g_cleared.v);  // a peça sai depois dos objetos dela
    if (removed > 0) {
        forgetDeck(g_cleared.v);
        say(false, "clear: %d more showed up later", removed);
    }
}
static bool isRiding(Vehicle cargo, Vehicle carrier);
static bool truckToClear(Vehicle* out) {
    if (exists(g_target)) {
        *out = g_target;
        return true;
    }
    Vehicle around[60];
    const Vector3 me = at(player());
    const int count = vehiclesNear(me, 25.0f, around, 60);
    float best = 3.5f;
    bool found = false;
    for (int i = 0; i < count; ++i) {
        Box b;
        if (!boxOf(around[i], &b) || fabsf(toLocal(around[i], me).z) > 5.0f) continue;
        const float d = distanceToBox(toLocal(around[i], me), b);
        if (d >= best) continue;
        bool riding = false;  // uma caminhonete em cima do caminhão pode ser mais larga do que ele
        for (int k = 0; k < count && !riding; ++k) riding = isRiding(around[i], around[k]);
        if (riding) continue;
        // Só os que levam carga: os da nossa lista ou, do tamanho de um caminhão, os que têm um piso à vista.
        Deck deck;
        if (!isHauler(around[i]) && !isPickup(around[i]) && !isPlatform(around[i]) && (b.high.y - b.low.y < 6.0f || !deckNow(around[i], &deck))) continue;
        best = d;
        found = true;
        *out = around[i];
    }
    return found;
}
// Com carga a medida pode falhar: vale a caixa do veículo, com um piso baixo.
static bool deckToClear(Vehicle truck, Deck* deck) {
    Box body;
    if (!boxOf(truck, &body)) return false;
    if (deckNow(truck, deck)) return true;
    *deck = Deck{body.low.y, body.high.y, body.low.z + 0.9f};
    Vector3 boot;
    if (isPickup(truck) && bootOf(truck, &boot)) *deck = Deck{boot.y, boot.y + 2.4f, boot.z - 0.1f};  // só a caçamba, sem a cabine
    return true;
}
// O que ainda há em cima e em volta, com o motivo de cada um ter ficado de fora: vai para o registro, junto do print.
static void tellLeft(Vehicle truck, const Deck& deck) {
    char beds[120];
    const Parts parts = partsOf(truck);
    bedNames(parts, beds, sizeof beds);
    say(false, "print: 0x%016llX, %s, %d cargo parts, floor from %.2f to %.2f at %.2f", key64(truck), beds, cargoParts(truck), deck.rear, deck.front, deck.height);
    const Things left = thingsOn(truck, deck, true);
    say(false, "print: %d things still on it", left.count);
}
// Pelo menu Debug: serve quando o mod acha que limpou e o jogador ainda vê algo.
static void shootNow() {
    openLog();  // não faz nada se já estiver aberto
    photograph(T("pedido", "asked"));
    Vehicle truck;
    Deck deck;
    if (truckToClear(&truck) && deckToClear(truck, &deck)) tellLeft(truck, deck);
    else say(false, "print: no truck nearby");
}
static void clearTruck() {
    if (inVehicle()) return say(true, T("saia do veículo e chegue perto do caminhão", "get out and walk up to the truck"));
    Vehicle truck;
    if (!truckToClear(&truck)) return say(true, T("nenhum caminhão para limpar por perto", "no truck to clear nearby"));
    if (truck == g_ramp.truck && exists(g_ramp.sheet)) return say(true, T("recolha a rampa antes de limpar", "put the ramp away before clearing"));
    if (ENTITY::GET_ENTITY_SPEED(truck) > STILL) return say(true, T("espere o caminhão parar", "wait for the truck to stop"));
    if (g_floor.truck == truck) dropFloor("clearing the truck");
    Deck deck;
    if (!deckToClear(truck, &deck)) return;
    g_untried = LOADS;
    const Things things = thingsOn(truck, deck, true);
    const bool foreignTruck = ENTITY::IS_ENTITY_A_MISSION_ENTITY(truck) != FALSE && madeIndex(truck) < 0;
    bool confirmed = false;
    if (foreignTruck || things.foreign > 0) {
        // Os criados por um menu, como o do Kerosene, também são assim: um segundo toque confirma.
        static Vehicle asked;
        static ULONGLONG until;
        const bool again = asked.valid() && asked == truck && GetTickCount64() < until;
        asked = again ? Vehicle{} : truck;
        until = GetTickCount64() + 20000;
        confirmed = again;
        if (!again) return say(true, T("o caminhão ou a carga pode ser de uma missão: escolha Limpar de novo para limpar mesmo assim", "the truck or its load may belong to a mission: pick Clear again to clear it anyway"));
    }
    char beds[120];
    const Parts parts = partsOf(truck);
    bedNames(parts, beds, sizeof beds);
    say(false, "clear: 0x%016llX, %d parts, %s, mission %d, %d objects seen, trailer hitched %d", key64(truck), parts.count, beds, foreignTruck ? 1 : 0, things.count, trailerOf(truck).valid() ? 1 : 0);
    int removed = cargoParts(truck), hidden = 0;
    removeThings(things, &removed, &hidden);
    const bool clean = sweep(truck, deck, confirmed, &removed, &hidden);
    if (g_leaving || !exists(truck)) return;
    forgetDeck(truck);
    say(false, "clear: done, %d removed, %d of them only hidden, %s", removed, hidden, clean ? "nothing else recognised" : "something may be left");
    keepClear(truck, deck, confirmed);
    if (g_debugShot && (!clean || removed == 0 || hidden > 0)) {
        WAIT(200);  // senão o print ainda mostra o que acabou de sair
        if (g_leaving || !exists(truck)) return;
        photograph(!clean ? T("limpar-sobrou", "clear-left") : removed == 0 ? T("limpar-nada", "clear-nothing") : T("limpar-escondeu", "clear-hidden"));
        tellLeft(truck, deck);
        if (g_leaving) return;
    }
    if (!clean) return say(true, T("tirei %d coisas, mas algo pode ter ficado em cima", "removed %d things, but something may be left on it"), removed);
    if (removed == 0) return say(true, T("não reconheci nada para tirar deste caminhão", "didn't recognise anything to remove from this truck"));
    say(true, T("caminhão limpo", "truck cleared"));
}

// ---------- A tampa ----------
// As que o mod abriu: a tampa que encosta no chão nunca responde "aberta por completo".
static Vehicle g_open[12];
static int g_openNext;
static int openIndex(Vehicle v) {
    for (int i = 0; i < 12; ++i)
        if (g_open[i].valid() && g_open[i] == v) return i;
    return -1;
}
static void noteOpen(Vehicle v, bool open) {
    const int index = openIndex(v);
    if (!open && index >= 0) g_open[index] = Vehicle{};
    if (open && index < 0) {
        g_open[g_openNext] = v;
        g_openNext = (g_openNext + 1) % 12;
    }
}
// Caminhonetes, Wastelander e carros respondem ao jogo; nos outros vale também o que o mod abriu.
static bool isFlapOpen(Vehicle v) {
    if (hiddenIndex(v) >= 0) return false;
    if (VEHICLE::IS_VEHICLE_DOOR_FULLY_OPEN(v, REAR_DOOR)) return true;
    return openIndex(v) >= 0 && !isPickup(v) && !hasGate(v) && (isHauler(v) || isGroundGate(v));
}
// Alguma coisa no lugar por onde a tampa passa ao fechar? Um veículo todo dentro da carroceria não atrapalha, mesmo encostado nela.
static bool shutBlocked(Vehicle v, float hinge, float spare, bool* byRider) {
    bool blocked = false;
    Vehicle around[60];
    const int count = vehiclesNear(at(v), SCAN_RADIUS, around, 60);
    for (int i = 0; i < count; ++i) {
        Box b;
        if (around[i] == v || around[i] == trailerOf(v) || trailerOf(around[i]) == v || !boxOf(around[i], &b)) continue;
        float left = 100, right = -100, back = 100, ahead = -100;
        for (int k = 0; k < 4; ++k) {
            const Vector3 p = toLocal(v, toWorld(around[i], Vector3{k & 1 ? b.high.x : b.low.x, k & 2 ? b.high.y : b.low.y, 0}));
            left = fminf(left, p.x);
            right = fmaxf(right, p.x);
            back = fminf(back, p.y);
            ahead = fmaxf(ahead, p.y);
        }
        const Vector3 middle = toLocal(v, at(around[i]));
        if (fabsf(middle.z) > 3.5f || left > 1.2f || right < -1.2f || ahead < hinge - 2.2f) continue;
        const float past = hinge - back;
        if (past <= (middle.y > hinge ? spare : 0.0f)) continue;
        say(false, "tailgate: 0x%016llX goes %.2f m past the hinge", key64(around[i]), past);
        if (byRider) *byRider = *byRider || isRiding(around[i], v);
        blocked = true;
    }
    return blocked;
}
static bool canHide(Vehicle v);
// Quanto um veículo pode passar da dobradiça sem atrapalhar. Onde a tampa pode sumir, nada, e já conta a 5 cm dela:
// com 0,6 m ela parou encostada no carro (2.1.2), e com 0,3 m fechou por dentro dele (2.1.3).
static float gateSpare(Vehicle v) { return isPickup(v) ? 0.25f : canHide(v) ? -0.05f : 0.6f; }
// Em cima de outro veículo? A tampa de um carro carregado não conta: vale a de quem o leva.
static bool isRiding(Vehicle cargo, Vehicle carrier) {
    Box c, t;
    if (cargo == carrier || !boxOf(cargo, &c) || !boxOf(carrier, &t) || c.high.y - c.low.y > t.high.y - t.low.y + 0.5f) return false;
    const Vector3 p = toLocal(carrier, at(cargo));
    const float above = p.z + c.low.z - t.low.z;
    if (fabsf(p.x) > 1.2f || p.y < t.low.y || p.y > t.high.y || above < 0.15f || above > 3.0f) return false;
    return !(trailerOf(cargo) == carrier) && !(trailerOf(carrier) == cargo);
}
// A tampa mais perto, em qualquer veículo.
static bool gateNear(Vehicle* out) {
    Vector3 there;
    if (exists(g_target)) {
        *out = g_target;
        return bootOf(g_target, &there);
    }
    Vehicle around[60];
    const Vector3 me = at(player());
    const Vehicle own = ownVehicle();
    const int count = vehiclesNear(me, SCAN_RADIUS, around, 60);
    float best = own.valid() ? 9.0f : 4.0f;
    bool found = false;
    for (int i = 0; i < count; ++i) {
        Vector3 boot;
        if (around[i] == own || !bootOf(around[i], &boot)) continue;
        const Vector3 p = toLocal(around[i], me);
        const float x = fmaxf(0.0f, fabsf(p.x - boot.x) - 0.9f), y = p.y - boot.y;
        const float d = fabsf(p.z - boot.z) > 2.5f ? 100.0f : sqrtf(x * x + y * y);
        if (d >= best) continue;
        bool riding = false;
        for (int k = 0; k < count && !riding; ++k) riding = k != i && isRiding(around[i], around[k]);
        if (riding) continue;
        best = d;
        found = true;
        *out = around[i];
    }
    return found;
}
static bool isLoaded(Vehicle v) {
    Vehicle around[60];
    const int count = vehiclesNear(at(v), SCAN_RADIUS, around, 60);
    for (int i = 0; i < count; ++i)
        if (isRiding(around[i], v)) return true;
    return false;
}
static int hitchOf(Vehicle cargo);
static Pose poseIn(Vehicle cargo, Vehicle carrier);
// Os veículos soltos em cima, presos no caminhão e sem colisão enquanto a tampa volta. O conserto mexe no caminhão:
// congelado no mundo, o veículo ficava para trás e acabava dentro do piso ou da tampa (2.1.3).
struct Held {
    Vehicle v;
    Vector3 spot;
    bool frozen = false;
};
static Held g_held[8];
static int g_heldCount;
static void holdRiders(Vehicle v) {
    Vehicle around[60];
    g_heldCount = 0;
    const int count = vehiclesNear(at(v), SCAN_RADIUS, around, 60);
    for (int i = 0; i < count && g_heldCount < 8; ++i) {
        const Vehicle rider = around[i];
        if (!isRiding(rider, v) || hitchOf(rider) >= 0 || ENTITY::IS_ENTITY_ATTACHED(rider)) continue;
        const Pose pose = poseIn(rider, v);
        g_held[g_heldCount++] = Held{rider, pose.at, false};  // antes de prender: descarregar durante a espera solta este
        ENTITY::SET_ENTITY_VELOCITY(rider, Vector3{0, 0, 0});
        ENTITY::SET_ENTITY_COLLISION(rider, FALSE, FALSE, FALSE);
        // 3 cm acima, para voltar pousando no piso, e não dentro dele.
        ENTITY::ATTACH_ENTITY_TO_ENTITY(rider, v, -1, plus(pose.at, Vector3{0, 0, 0.03f}), turnOf(pose), FALSE, FALSE, FALSE, FALSE, 2);
    }
}
// O jogo recusou prender? Sem colisão e solto, ele cairia pelo piso: volta a ter colisão e fica congelado.
static void checkHeld(Vehicle v) {
    for (int i = 0; i < g_heldCount; ++i) {
        const Vehicle rider = g_held[i].v;
        if (g_held[i].frozen || !exists(rider) || ENTITY::IS_ENTITY_ATTACHED_TO_ENTITY(rider, v)) continue;
        g_held[i].frozen = true;
        ENTITY::SET_ENTITY_COLLISION(rider, TRUE, TRUE, FALSE);
        ENTITY::FREEZE_ENTITY_POSITION(rider, TRUE);
        say(false, "tailgate: 0x%016llX could not be held, frozen instead", key64(rider));
    }
}
static void letHeld() {
    for (int i = 0; i < g_heldCount; ++i) {
        const Vehicle rider = g_held[i].v;
        if (!exists(rider)) continue;
        if (g_held[i].frozen) ENTITY::FREEZE_ENTITY_POSITION(rider, FALSE);
        if (ENTITY::IS_ENTITY_ATTACHED(rider)) ENTITY::DETACH_ENTITY(rider, FALSE, FALSE);
        ENTITY::SET_ENTITY_COLLISION(rider, TRUE, TRUE, FALSE);
        PHYSICS::ACTIVATE_PHYSICS(rider);
    }
    g_heldCount = 0;
}
// Em todos os caminhões: com um veículo no caminho ao fechar, a tampa some. Ao abrir, volta. Caminhonetes e carretinhas, não.
// Ela é uma porta do caminhão, e não um objeto à parte: o jogo a tira como porta quebrada, e só o conserto do caminhão a devolve.
static bool canHide(Vehicle v) {
    static const uint64_t TRAILERS[] = {0xFE29572E616C25ADull, 0x8FFF5E427EB5B1CEull, 0xE629C6719A92536Full, 0x36A5593334CF0B3Aull, 0xF3482F1C2BBA4F6Full};
    return isHauler(v) && !isGroundGate(v) && !isPickup(v) && !isIn(TRAILERS, modelOf(v));
}
// A tampa aberta está mesmo lá? Raios para baixo onde ela encosta no chão, depois do para-choque do veículo de cima.
static bool flapThere(Vehicle v, float hinge, float height) {
    for (const float y : {0.95f, 1.1f, 1.25f})
        for (float x = -0.9f; x < 0.95f; x += 0.15f) {
            Vector3 hit;
            if (probeLine(v, Vector3{x, hinge - y, height + 0.1f}, Vector3{x, hinge - y, height - 1.2f}, 511, player(), &hit) > 0) return true;
        }
    return false;
}
static void mendGate(Vehicle v, bool open);
static bool hideGate(Vehicle v, const Vector3& boot) {
    int slot = -1;
    for (int i = 0; i < 8 && slot < 0; ++i)
        if (!exists(g_hidden[i].v)) slot = i;
    if (slot < 0) return false;
    const bool before = flapThere(v, boot.y, boot.z);
    g_hidden[slot].boot = boot;
    g_hidden[slot].v = v;  // antes do WAIT: descarregar no meio também devolve a tampa
    VEHICLE::SET_DOOR_ALLOWED_TO_BE_BROKEN_OFF(v, REAR_DOOR, TRUE);
    VEHICLE::SET_VEHICLE_DOOR_BROKEN(v, REAR_DOOR, TRUE);
    WAIT(300);
    if (g_leaving || !exists(v)) return false;
    // A tampa curta, como a do Wastelander, não chega aos raios: aí valem as respostas do jogo.
    const bool after = flapThere(v, boot.y, boot.z), broken = VEHICLE::_IS_VEHICLE_DOOR_BROKEN(v, REAR_DOOR) != FALSE, open = VEHICLE::IS_VEHICLE_DOOR_FULLY_OPEN(v, REAR_DOOR) != FALSE;
    Vector3 bone{};
    const bool found = boneAt(v, BOOT, &bone);
    say(false, "tailgate: hidden 0x%016llX, seen by rays %d before and %d after, broken %d, open %d, hinge %d at %.2f %.2f, was %.2f %.2f", key64(v), before ? 1 : 0, after ? 1 : 0, broken ? 1 : 0,
        open ? 1 : 0, found ? 1 : 0, bone.y, bone.z, boot.y, boot.z);
    if (before ? !after : broken) {  // "open" continua 1 com a tampa fora (visto na 2.1.1)
        noteOpen(v, false);
        return true;
    }
    mendGate(v, true);
    return false;
}
// Conserta e já deixa aberta no mesmo quadro, para a tampa não bater no veículo de cima.
static void mendGate(Vehicle v, bool open) {
    const int index = hiddenIndex(v);
    if (index >= 0) g_hidden[index].v = Vehicle{};
    VEHICLE::SET_VEHICLE_FIXED(v);
    if (open) VEHICLE::SET_VEHICLE_DOOR_OPEN(v, REAR_DOOR, FALSE, TRUE);
    noteOpen(v, open);
}
static int putBack(Vehicle v, const Parts& had) {
    const Parts has = partsOf(v);
    int lost = 0;
    for (int i = 0; i < had.count; ++i)
        if (!has.has(had.id[i])) {
            ++lost;
            addVehiclePart(v, had.id[i]);
        }
    return lost;
}
static void mendWhole(Vehicle v) {  // fechada, e com as peças que o conserto tirar
    const Parts had = partsOf(v);
    mendGate(v, false);
    WAIT(300);
    if (g_leaving || !exists(v)) return;
    say(false, "tailgate: back and closed, %d parts put back", putBack(v, had));
}
static bool showGate(Vehicle v, const Vector3& boot) {
    const Parts had = partsOf(v);
    holdRiders(v);
    mendGate(v, true);
    // Na 2.1.1 ela voltou fechada: o pedido de abrir no quadro do conserto não valeu. Repete até ver a tampa aberta.
    const ULONGLONG start = GetTickCount64();
    bool there = false, slow = false, whole = false;
    int asked = 1, lost = 0;
    for (;;) {
        WAIT(50);
        if (g_leaving || !exists(v)) {
            letHeld();
            return false;
        }
        if (asked == 1) checkHeld(v);
        const ULONGLONG passed = GetTickCount64() - start;
        if (!whole && passed >= 300) {
            whole = true;
            lost = putBack(v, had);
        }
        there = flapThere(v, boot.y, boot.z) || VEHICLE::IS_VEHICLE_DOOR_FULLY_OPEN(v, REAR_DOOR);
        if ((there && passed >= 400) || passed >= 3000) break;
        if (there || slow) continue;
        slow = passed >= 1200;  // de uma vez não foi: abre no passo normal, uma vez só
        VEHICLE::SET_VEHICLE_DOOR_OPEN(v, REAR_DOOR, FALSE, slow ? FALSE : TRUE);
        ++asked;
    }
    if (!there) {  // voltou fechada: some de novo se há veículo no caminho, para não empurrar; senão, a próxima vez que apertar abre
        noteOpen(v, false);
        if (shutBlocked(v, boot.y, gateSpare(v))) hideGate(v, boot);
    }
    Held was[8];
    const int held = g_heldCount;
    std::copy(g_held, g_held + held, was);
    letHeld();
    if (g_leaving || !exists(v)) return false;
    say(false, "tailgate: shown again, there %d, asked %d times, %d parts put back, broken %d", there ? 1 : 0, asked, lost, VEHICLE::_IS_VEHICLE_DOOR_BROKEN(v, REAR_DOOR) ? 1 : 0);
    if (held > 0) WAIT(500);
    if (g_leaving || !exists(v)) return false;
    for (int i = 0; i < held; ++i) {
        if (!exists(was[i].v)) continue;
        const Vector3 moved = toLocal(v, at(was[i].v)) - was[i].spot;
        say(false, "tailgate: 0x%016llX let go, moved %.2f %.2f %.2f since", key64(was[i].v), moved.x, moved.y, moved.z);
    }
    return there;
}
// Com o mod desligado, a tampa continua escondida enquanto houver veículo em cima, como o engate. Vazio e parado, ela volta fechada.
static void returnGates() {
    static ULONGLONG next;
    if (GetTickCount64() < next) return;
    next = GetTickCount64() + 1000;
    for (auto& hidden : g_hidden) {
        const Vehicle v = hidden.v;
        if (!v.valid()) continue;
        if (!exists(v)) hidden.v = Vehicle{};
        else if (ENTITY::GET_ENTITY_SPEED(v) < 0.5f && !isLoaded(v)) mendWhole(v);
    }
}
// Quanto a tampa está deitada para trás: abaixo de 1 conta como de pé (uns 17 graus, ou 18 cm nas curtas).
// Raios de trás para a frente, no ponto mais alto em que ela aparece.
static bool gateLean(Vehicle v, const Vector3& boot, float* lean) {
    for (const float up : {0.9f, 0.6f, 0.35f, 0.2f}) {
        bool found = false;
        for (const float x : {-0.7f, -0.35f, 0.0f, 0.35f, 0.7f}) {
            Vector3 hit;
            if (probeLine(v, Vector3{x, boot.y - 1.6f, boot.z + up}, Vector3{x, boot.y + 0.3f, boot.z + up}, 511, player(), &hit) <= 0) continue;
            const float now = (boot.y - hit.y) / fmaxf(0.3f * up, 0.18f);
            *lean = found ? fmaxf(*lean, now) : now;
            found = true;
        }
        if (found) return true;
    }
    return false;
}
// Depois de mandar fechar com um veículo em cima: a tampa chegou de pé? false: parou no veículo.
static bool shutWhole(Vehicle v, const Vector3& boot) {
    const ULONGLONG start = GetTickCount64();
    float lean = 0;
    bool seen = false;
    int upright = 0;
    while (GetTickCount64() - start < 3500 && upright < 2) {
        WAIT(150);
        if (g_leaving || !exists(v)) return true;
        if (GetTickCount64() - start < 600) continue;  // ainda deitada, os raios passam por cima dela
        seen = gateLean(v, boot, &lean);
        upright = seen && lean < 1.0f ? upright + 1 : 0;
    }
    say(false, "tailgate: after closing, seen %d, leaning %.2f, upright %d", seen ? 1 : 0, lean, upright >= 2 ? 1 : 0);
    return upright >= 2 || (!seen && !flapThere(v, boot.y, boot.z));  // fora da vista dos dois lados: fica como o jogo deixou
}
static bool openOrShut(Vehicle v, bool open) {
    Vector3 boot;
    if (!bootOf(v, &boot)) return false;
    if (open && hiddenIndex(v) >= 0) {
        if (!showGate(v, boot) && !g_leaving) say(true, hiddenIndex(v) >= 0 ? T("a tampa não abriu com o veículo no caminho", "the tailgate didn't open with the vehicle in the way")
                                                                                  : T("a tampa voltou fechada: escolha abrir de novo", "the tailgate came back closed: pick open again"));
        return true;
    }
    if (!open) {
        bool byRider = false;
        if ((isHauler(v) || isPickup(v)) && shutBlocked(v, boot.y, gateSpare(v), &byRider)) {
            if (byRider && canHide(v)) {
                const bool gone = hideGate(v, boot);
                if (!gone && !g_leaving) say(true, T("não consegui fechar nem esconder a tampa", "couldn't close or hide the tailgate"));
                return gone;
            }
            say(true, T("tem um veículo na tampa: tire ele antes de fechar", "there is a vehicle on the tailgate: move it before closing"));
            return false;
        }
        const Vector3 me = toLocal(v, at(player()));
        if (!inVehicle() && isHauler(v) && fabsf(me.x) < 1.1f && me.y < boot.y - 0.1f && me.y > boot.y - 1.6f && fabsf(me.z - boot.z) < 2.0f) {
            say(true, T("saia de cima da tampa", "step off the tailgate"));
            return false;
        }
        const bool watch = canHide(v) && isLoaded(v);
        VEHICLE::SET_VEHICLE_DOOR_SHUT(v, REAR_DOOR, FALSE);
        if (watch) {
            const bool whole = shutWhole(v, boot);
            const bool gone = !whole && hideGate(v, boot);
            if (g_leaving || !exists(v)) return false;
            if (!whole) {
                if (!gone) say(true, T("não consegui fechar nem esconder a tampa", "couldn't close or hide the tailgate"));
                return gone;
            }
        }
    } else {
        VEHICLE::SET_VEHICLE_DOOR_OPEN(v, REAR_DOOR, FALSE, FALSE);
    }
    noteOpen(v, open);
    say(false, "tailgate: %s 0x%016llX", open ? "opening" : "closing", key64(v));
    return true;
}
static void toggleGate() {
    Vehicle v;
    const bool found = gateNear(&v), withGate = exists(g_ramp.sheet) && g_ramp.ready && (g_ramp.narrow || hasGate(g_ramp.truck));
    // Com a rampa posta na tampa, as duas vão juntas.
    if (withGate && (found ? v == g_ramp.truck : length(at(player()) - g_ramp.truckAt) < 12.0f)) return closeRamp();
    if (!found) return say(true, T("nenhuma tampa por perto", "no tailgate nearby"));
    if (ENTITY::GET_ENTITY_SPEED(v) > STILL) return say(true, T("espere o veículo parar", "wait for the vehicle to stop"));
    if (!isPickup(v)) {
        openOrShut(v, !isFlapOpen(v));
        return;
    }
    // Caminhonete: a tampa e a rampa de moto vão juntas. Aberta por nós e vazia, é porque a rampa não coube: fecha.
    if (isFlapOpen(v) && (g_refused == v || (openIndex(v) >= 0 && !isLoaded(v)))) {
        g_refused = Vehicle{};
        openOrShut(v, false);
        return;
    }
    Vector3 boot;
    if (!bootOf(v, &boot)) return;
    if (exists(g_ramp.sheet) && rampBusy()) return say(true, T("tem um veículo na outra rampa: tire ele antes", "there is a vehicle on the other ramp: move it first"));
    dropRamp("another one was asked for");
    openRamp(v, Deck{boot.y, boot.y + 1.5f, boot.z}, true);
}

// ---------- O engate ----------
// Prende no caminhão tudo o que está em cima dele, onde estiver, e solta de novo. Preso, o veículo fica sem colisão, desligado,
// com o freio de mão e congelado (ou apoiado de verdade no piso, no jeito 2).
static const float NO_FLOOR = -100.0f;
struct Hitch {
    Vehicle cargo, carrier;
    Vector3 spot;
    Pose base;             // como ele estava em cima, antes de prender
    float rest[2] = {};    // a altura das rodas da frente e de trás nele, com o peso no piso
    float along[2] = {};   // e onde cada eixo fica
    float last[2] = {}, lifted[2] = {};  // a última queda lida e a que já foi compensada
    bool measured = false, checked = false, madeMission = false, frozen = false;
    ULONGLONG next = 0, since = 0, look = 0;
    float floor = NO_FLOOR;  // a altura do piso firme em que ele foi engatado
    int way = -1;  // o jeito de segurar as rodas que está valendo
};
static Hitch g_hitches[8];
static int g_hitchCount;
// Sem contato com o piso, a roda gira (só congelado, na 2.1.0) ou cai até o fim da suspensão (os quatro jeitos da 2.1.1). Então:
enum { WAY_LIFT, WAY_GROUND, WAYS };  // rodas paradas e caídas, com o veículo erguido o tanto que elas caíram; ou apoiado no piso, com contato
static volatile int g_wheelMode = WAY_LIFT;
// A altura e o lugar dos eixos da frente e de trás, vistos do próprio veículo. A moto tem uma roda por eixo.
static bool axlesOf(Vehicle v, float height[2], float along[2]) {
    static const int NAMES[2][3] = {{joaat("wheel_lf"), joaat("wheel_rf"), joaat("wheel_f")}, {joaat("wheel_lr"), joaat("wheel_rr"), joaat("wheel_r")}};
    for (int i = 0; i < 2; ++i) {
        int count = 0;
        height[i] = along[i] = 0;
        for (const int name : NAMES[i]) {
            Vector3 wheel;
            if (!boneAt(v, name, &wheel)) continue;
            height[i] += wheel.z;
            along[i] += wheel.y;
            ++count;
        }
        if (count == 0) return false;
        height[i] /= static_cast<float>(count);
        along[i] /= static_cast<float>(count);
    }
    return along[0] - along[1] > 0.5f;
}
static int hitchOf(Vehicle cargo) {
    for (int i = 0; i < g_hitchCount; ++i)
        if (g_hitches[i].cargo == cargo) return i;
    return -1;
}
static void release(int index, bool moving) {
    Hitch h = g_hitches[index];
    g_hitches[index] = g_hitches[--g_hitchCount];
    if (!exists(h.cargo)) return;
    VEHICLE::SET_DISABLE_SUPERDUMMY(h.cargo, FALSE);
    ENTITY::FREEZE_ENTITY_POSITION(h.cargo, FALSE);
    if (ENTITY::IS_ENTITY_ATTACHED(h.cargo)) ENTITY::DETACH_ENTITY(h.cargo, FALSE, FALSE);
    ENTITY::SET_ENTITY_COLLISION(h.cargo, TRUE, TRUE, FALSE);
    VEHICLE::SET_VEHICLE_HANDBRAKE(h.cargo, FALSE);
    PHYSICS::ACTIVATE_PHYSICS(h.cargo);
    if (moving && exists(h.carrier)) {  // solto no caminho, segue na velocidade de quem o levava
        const float speed = ENTITY::GET_ENTITY_SPEED(h.carrier);
        if (speed > STILL && speed < 100.0f) ENTITY::SET_ENTITY_VELOCITY(h.cargo, times(ENTITY::GET_ENTITY_FORWARD_VECTOR(h.carrier), speed));
    }
    if (h.madeMission) {
        alignas(16) Entity copy = h.cargo;  // o jogo escreve no ponteiro
        ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(reinterpret_cast<Any>(&copy));
    }
}
static void releaseAll() {
    while (g_hitchCount > 0) release(g_hitchCount - 1, true);
}
static Pose poseIn(Vehicle cargo, Vehicle carrier) {
    const Vector3 zero = toLocal(carrier, toWorld(cargo, Vector3{0, 0, 0}));
    Pose p;
    p.at = toLocal(carrier, at(cargo));
    p.right = toLocal(carrier, toWorld(cargo, Vector3{1, 0, 0})) - zero;
    p.front = toLocal(carrier, toWorld(cargo, Vector3{0, 1, 0})) - zero;
    p.up = toLocal(carrier, toWorld(cargo, Vector3{0, 0, 1})) - zero;
    return p;
}
static void fasten(Hitch* h, const Pose& pose, bool solid) {
    h->spot = pose.at;
    ENTITY::FREEZE_ENTITY_POSITION(h->cargo, FALSE);
    if (ENTITY::IS_ENTITY_ATTACHED(h->cargo)) ENTITY::DETACH_ENTITY(h->cargo, FALSE, FALSE);  // solta e prende no mesmo quadro
    ENTITY::SET_ENTITY_COLLISION(h->cargo, solid ? TRUE : FALSE, solid ? TRUE : FALSE, FALSE);
    ENTITY::ATTACH_ENTITY_TO_ENTITY(h->cargo, h->carrier, -1, pose.at, turnOf(pose), FALSE, FALSE, solid ? TRUE : FALSE, FALSE, 2);
    VEHICLE::SET_VEHICLE_HANDBRAKE(h->cargo, TRUE);
    if (!solid) ENTITY::FREEZE_ENTITY_POSITION(h->cargo, TRUE);
    h->frozen = !solid;
}
static bool hitch(Vehicle cargo, Vehicle carrier) {
    if (g_hitchCount >= static_cast<int>(std::size(g_hitches))) return false;
    Hitch h;
    h.cargo = cargo;
    h.carrier = carrier;
    h.base = poseIn(cargo, carrier);
    h.measured = axlesOf(cargo, h.rest, h.along);
    if (g_floor.ready && g_floor.truck == carrier) h.floor = g_floor.deck.height;
    h.madeMission = !ENTITY::IS_ENTITY_A_MISSION_ENTITY(cargo);
    if (h.madeMission) ENTITY::SET_ENTITY_AS_MISSION_ENTITY(cargo, TRUE, TRUE);
    VEHICLE::SET_VEHICLE_ENGINE_ON(cargo, FALSE, TRUE, FALSE);  // o motor ligado faz girar as rodas de tração
    VEHICLE::SET_VEHICLE_HANDBRAKE(cargo, TRUE);
    ENTITY::SET_ENTITY_VELOCITY(cargo, Vector3{0, 0, 0});
    fasten(&h, h.base, false);
    g_hitches[g_hitchCount++] = h;  // daqui em diante, o descarregamento solta
    WAIT(300);
    const int index = hitchOf(cargo);
    if (g_leaving || index < 0) return false;
    const bool held = exists(cargo) && exists(carrier) && ENTITY::IS_ENTITY_ATTACHED_TO_ENTITY(cargo, carrier);
    const float off = held ? length(toLocal(carrier, at(cargo)) - h.spot) : 100.0f;
    say(false, "hitch: 0x%016llX on 0x%016llX, held %d, off by %.3f m, wheels found %d at %.3f and %.3f", key64(cargo), key64(carrier), held ? 1 : 0, off, h.measured ? 1 : 0, h.rest[0], h.rest[1]);
    if (!held || off > 0.3f) {
        release(index, false);
        return false;
    }
    return true;
}
static int ridersOf(Vehicle carrier, Vehicle* out, int cap) {
    Vehicle around[60];
    const int count = vehiclesNear(at(carrier), SCAN_RADIUS, around, 60);
    int found = 0;
    for (int i = 0; i < count && found < cap; ++i)
        if (isRiding(around[i], carrier)) out[found++] = around[i];
    return found;
}
// Quem leva: o veículo em que o jogador está, ou a carreta dele; a pé, o mais perto que tenha algo em cima.
static bool carrierNear(Vehicle* out) {
    Vehicle one[1];
    if (exists(g_target)) {
        *out = g_target;
        return ridersOf(g_target, one, 1) > 0;
    }
    const Vehicle own = ownVehicle();
    if (exists(own)) {
        for (const Vehicle v : {own, trailerOf(own)})
            if (exists(v) && ridersOf(v, one, 1) > 0) {
                *out = v;
                return true;
            }
        return false;
    }
    Vehicle around[60];
    const Vector3 me = at(player());
    const int count = vehiclesNear(me, SCAN_RADIUS, around, 60);
    float best = 4.0f;
    bool found = false;
    for (int i = 0; i < count; ++i) {
        Box b;
        if (!boxOf(around[i], &b)) continue;
        const float d = distanceToBox(toLocal(around[i], me), b);
        if (d >= best || ridersOf(around[i], one, 1) == 0) continue;
        best = d;
        found = true;
        *out = around[i];
    }
    return found;
}
// ---------- O engate do próprio jogo (página de testes) ----------
// Os números vieram dos scripts do jogo: ver notebook/functions.md. Nenhum deles tinha sido testado antes da 2.3.1.
static void gameTie(Vehicle cargo, Vehicle carrier, int slot) { vh::invoke<void>(0x239E7047ECACEBD3ull, cargo, carrier, slot); }
static void gameUntie(Vehicle carrier, Vehicle cargo) { vh::invoke<void>(0x91753F641F5D1848ull, carrier, cargo); }
static Entity gameSlot(Vehicle carrier, int slot) { return vh::invoke<Entity>(0xFE34BDA9FCF6B6B6ull, carrier, slot); }
static bool gameTied(Vehicle a, Vehicle b) { return vh::invoke<BOOL>(0xCF8C9C9D77880E7Aull, a, b) != FALSE; }
static bool gameLoaded(Vehicle carrier) { return vh::invoke<BOOL>(0x6740619AD7787698ull, carrier) != FALSE; }
static struct {
    Vehicle cargo, carrier;
    Pose before;
    float rest[2] = {}, along[2] = {};
    bool madeMission = false;
    ULONGLONG since = 0, next = 0, until = 0;  // until: soltando, à espera do jogo
    bool stuck = false;                        // o jogo não soltou: só tenta de novo a pedido
    int told = 0;
} g_tied;
static bool isGameTied(Vehicle cargo, Vehicle carrier) { return ENTITY::IS_ENTITY_ATTACHED_TO_ENTITY(cargo, carrier) || gameTied(cargo, carrier) || gameTied(carrier, cargo); }
static void forgetGameTie(const char* why) {
    const auto t = g_tied;
    g_tied.cargo = g_tied.carrier = Vehicle{};
    g_tied.until = 0;
    g_tied.stuck = false;
    say(false, "game tie: over, %s", why);
    if (!exists(t.cargo)) return;
    ENTITY::SET_ENTITY_COLLISION(t.cargo, TRUE, TRUE, FALSE);
    PHYSICS::ACTIVATE_PHYSICS(t.cargo);
    if (t.madeMission) {
        alignas(16) Entity copy = t.cargo;
        ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(reinterpret_cast<Any>(&copy));
    }
}
// Verdadeiro: soltou agora. Falso: ainda preso, e watchGameTie confere por mais um segundo e avisa.
static bool releaseGameTie(const char* why) {
    if (!g_tied.cargo.valid()) return true;
    const Vehicle cargo = g_tied.cargo, carrier = g_tied.carrier;
    const auto held = [&] { return exists(cargo) && exists(carrier) && isGameTied(cargo, carrier); };
    if (held()) {
        gameUntie(carrier, cargo);
        say(false, "game tie: release, carrier first: held %d", held() ? 1 : 0);
    }
    if (held()) {
        gameUntie(cargo, carrier);
        say(false, "game tie: release, cargo first: held %d", held() ? 1 : 0);
    }
    if (held()) {
        ENTITY::DETACH_ENTITY(cargo, FALSE, FALSE);
        say(false, "game tie: plain detach: held %d", held() ? 1 : 0);
    }
    if (!g_leaving && held()) {
        g_tied.until = GetTickCount64() + 1000;
        g_tied.stuck = false;
        return false;
    }
    forgetGameTie(why);
    return true;
}
static void tellSlots(Vehicle carrier) {
    say(false, "slots: is any vehicle on 0x%016llX?", key64(carrier));  // antes de cada pergunta: se o jogo cair, a última linha diz onde
    say(false, "slots: %d", gameLoaded(carrier) ? 1 : 0);
    for (const int slot : {0, -1, 1, 2}) {  // os scripts do jogo perguntam por estas quatro
        say(false, "slots: asking for %d", slot);
        const Entity held = gameSlot(carrier, slot);
        if (exists(held)) say(false, "slots: %d holds 0x%016llX", slot, key64(held));
    }
    say(false, "slots: done");
}
static void tellRide(const char* who, Vehicle cargo, Vehicle carrier) {
    const Vector3 p = toLocal(carrier, at(cargo)), front = toLocal(carrier, toWorld(cargo, Vector3{0, 1, 0})) - p;
    const Entity on = ENTITY::IS_ENTITY_ATTACHED(cargo) ? ENTITY::GET_ENTITY_ATTACHED_TO(cargo) : Entity{};
    float height[2] = {}, along[2] = {};
    const bool axles = axlesOf(cargo, height, along);
    say(false, "%s: 0x%016llX on 0x%016llX, at %.3f %.3f %.3f, front %.2f %.2f %.2f, wheels %d %.3f %.3f", who, key64(cargo), key64(carrier), p.x, p.y, p.z, front.x, front.y, front.z, axles ? 1 : 0, height[0], height[1]);
    say(false, "%s: attached %d, to 0x%016llX, to this one %d, game says %d %d, no collision %d, mission %d, lock %d, speed %.2f", who, ENTITY::IS_ENTITY_ATTACHED(cargo) ? 1 : 0, exists(on) ? key64(on) : 0ull,
        ENTITY::IS_ENTITY_ATTACHED_TO_ENTITY(cargo, carrier) ? 1 : 0, gameTied(cargo, carrier) ? 1 : 0, gameTied(carrier, cargo) ? 1 : 0, ENTITY::GET_ENTITY_COLLISION_DISABLED(cargo) ? 1 : 0,
        ENTITY::IS_ENTITY_A_MISSION_ENTITY(cargo) ? 1 : 0, VEHICLE::GET_VEHICLE_DOOR_LOCK_STATUS(cargo), ENTITY::GET_ENTITY_SPEED(cargo));
}
// As peças de "Tow Strap", a fita de amarrar. Pelo grupo delas, talvez sejam só a cor de uma fita que o modelo já tem.
static bool isStrap(uint32_t part) {
    static const uint32_t STRAPS[] = {0xD5CD9ED4u, 0x2D47FAD6u, 0x238B4AC1u, 0x8728114Au, 0xCEB2C285u, 0xD5FE3AC2u, 0x77EC28BDu, 0xBC2DE1A2u, 0x4C1FC982u, 0x62A0D8F1u};
    return std::find(std::begin(STRAPS), std::end(STRAPS), part) != std::end(STRAPS);
}
static void tellParts(const char* who, const Parts& p) {
    char text[200];
    int n = 0;
    for (int i = 0; i < p.count; ++i) {
        n += snprintf(text + n, sizeof text - n, " %08X%s", p.id[i], isStrap(p.id[i]) ? "=STRAP" : "");
        if (n < 170 && i + 1 < p.count) continue;
        say(false, "%s parts (%d):%s", who, p.count, text);
        n = 0;
    }
}
static int tellObjects(Vehicle a, Vehicle b) {  // objetos presos em um dos dois: a fita pode ser um deles
    static Entity all[1000];
    const int count = std::clamp(worldGetAll(VH_WORLD_OBJECTS, all, 1000), 0, 1000);
    int found = 0;
    for (int i = 0; i < count; ++i) {
        if (!exists(all[i]) || !ENTITY::IS_ENTITY_ATTACHED(all[i])) continue;
        const bool onA = ENTITY::IS_ENTITY_ATTACHED_TO_ENTITY(all[i], a) != FALSE, onB = exists(b) && ENTITY::IS_ENTITY_ATTACHED_TO_ENTITY(all[i], b);
        if (!onA && !onB) continue;
        const Vector3 p = toLocal(a, at(all[i]));
        if (++found <= 20) say(false, "object: 0x%016llX tied to the %s, at %.2f %.2f %.2f", key64(all[i]), onA ? "carrier" : "cargo", p.x, p.y, p.z);
    }
    return found;
}
// O mais perto que leve algo; sem nenhum, o mais perto. Quem está em cima de outro não conta.
static void examine() {
    Vehicle around[60];
    const Vector3 me = at(player());
    const Vehicle own = ownVehicle();
    const int count = vehiclesNear(me, SCAN_RADIUS + 5.0f, around, 60);
    const auto rides = [&](Vehicle cargo, Vehicle carrier) {
        Box c, t;
        if (cargo == carrier || !boxOf(cargo, &c) || !boxOf(carrier, &t)) return false;
        if (trailerOf(cargo) == carrier || trailerOf(carrier) == cargo || c.high.y - c.low.y > t.high.y - t.low.y + 0.5f) return false;
        const Vector3 p = toLocal(carrier, at(cargo));
        const float above = p.z + c.low.z - t.low.z;
        return fabsf(p.x) < 1.5f && p.y > t.low.y && p.y < t.high.y && above > 0.15f && above < 5.0f;  // também o andar de cima de uma cegonha
    };
    Vehicle best{};
    float nearest = 1000.0f;
    for (int i = 0; i < count; ++i) {
        Box b;
        if (around[i] == own || !boxOf(around[i], &b)) continue;
        if (!isHauler(around[i]) && !isPickup(around[i]) && !isPlatform(around[i]) && b.high.y - b.low.y < 6.0f) continue;
        float d = distanceToBox(toLocal(around[i], me), b);
        if (d > 10.0f) continue;
        bool loaded = false, riding = false;
        for (int k = 0; k < count; ++k) {
            loaded = loaded || rides(around[k], around[i]);
            riding = riding || rides(around[i], around[k]);
        }
        if (riding) continue;
        if (!loaded) d += 100.0f;
        if (d >= nearest) continue;
        nearest = d;
        best = around[i];
    }
    if (!exists(best)) return say(true, T("chegue perto do caminhão ou da carreta", "walk up to the truck or the trailer"));
    Box box;
    boxOf(best, &box);
    say(false, "examine: 0x%016llX, %.2f x %.2f x %.2f m, trailer behind it %d, speed %.2f", key64(best), box.high.x - box.low.x, box.high.y - box.low.y, box.high.z - box.low.z, trailerOf(best).valid() ? 1 : 0,
        ENTITY::GET_ENTITY_SPEED(best));
    tellParts("carrier", partsOf(best));
    Deck deck;
    if (deckNow(best, &deck)) say(false, "examine: floor from %.2f to %.2f at %.2f", deck.rear, deck.front, deck.height);
    else deck = Deck{box.low.y, box.high.y, box.low.z + 0.9f};
    tellLayers(best, deck);
    tellSlots(best);
    int cargo = 0;
    for (int i = 0; i < count; ++i) {
        if (!exists(around[i]) || !exists(best) || !(rides(around[i], best) || ENTITY::IS_ENTITY_ATTACHED_TO_ENTITY(around[i], best))) continue;
        ++cargo;
        tellRide("cargo", around[i], best);
        tellParts("cargo", partsOf(around[i]));
        tellObjects(best, around[i]);
    }
    const int objects = tellObjects(best, Vehicle{});
    say(false, "examine: done, %d vehicles and %d objects on it (only objects a script knows are listed)", cargo, objects);
    say(true, T("examinei: %d veículos em cima. Ficou no registro", "examined: %d vehicles on top. It is in the log"), cargo);
}
static void toggleGameTie() {
    if (g_tied.cargo.valid()) {
        if (releaseGameTie("by the player")) say(true, T("soltei", "released"));
        return;
    }
    Vehicle carrier, riders[8], cargo{};
    if (!carrierNear(&carrier)) return say(true, T("nenhum veículo em cima de outro por perto", "no vehicle on top of another nearby"));
    if (ENTITY::GET_ENTITY_SPEED(carrier) > 0.5f) return say(true, T("pare primeiro", "stop first"));
    const int count = ridersOf(carrier, riders, 8);
    for (int i = 0; i < count && !cargo.valid(); ++i)
        if (hitchOf(riders[i]) < 0 && !isGameTied(riders[i], carrier) && !ENTITY::IS_ENTITY_ATTACHED(riders[i]) && !PED::IS_PED_IN_VEHICLE(player(), riders[i], FALSE, FALSE, FALSE)) cargo = riders[i];
    if (!cargo.valid()) return say(true, T("solte o que está em cima e saia dele antes", "release what is on top and get out of it first"));
    const Parts carrierHad = partsOf(carrier), cargoHad = partsOf(cargo);
    g_tied.before = poseIn(cargo, carrier);
    axlesOf(cargo, g_tied.rest, g_tied.along);
    tellRide("before", cargo, carrier);
    g_tied.madeMission = !ENTITY::IS_ENTITY_A_MISSION_ENTITY(cargo);
    if (g_tied.madeMission) ENTITY::SET_ENTITY_AS_MISSION_ENTITY(cargo, TRUE, TRUE);
    g_tied.cargo = cargo;  // daqui em diante, o descarregamento solta
    g_tied.carrier = carrier;
    g_tied.told = 0;
    g_tied.until = 0;
    g_tied.stuck = false;
    bool held = false;
    for (const int slot : {0, -1}) {
        say(false, "game tie: asking for slot %d", slot);
        gameTie(cargo, carrier, slot);
        WAIT(500);
        if (g_leaving || !(g_tied.cargo == cargo)) return;
        if (!exists(cargo) || !exists(carrier)) return forgetGameTie("something is gone");
        held = isGameTied(cargo, carrier);
        say(false, "game tie: slot %d, held %d", slot, held ? 1 : 0);
        if (held) break;
    }
    tellSlots(carrier);
    tellRide("after", cargo, carrier);
    if (!held) {
        releaseGameTie("the game did not hold it");
        return say(true, T("o jogo não prendeu este veículo", "the game didn't tie this vehicle"));
    }
    g_tied.since = GetTickCount64();
    g_tied.next = g_tied.since + 1500;
    const auto fresh = [](const char* who, const Parts& now, const Parts& had) {
        Parts added;
        for (int i = 0; i < now.count; ++i)
            if (!had.has(now.id[i])) added.id[added.count++] = now.id[i];
        say(false, "game tie: %s got %d new parts", who, added.count);
        tellParts(who, added);
    };
    fresh("carrier", partsOf(carrier), carrierHad);
    fresh("cargo", partsOf(cargo), cargoHad);
    say(false, "game tie: %d objects tied to them", tellObjects(carrier, cargo));
    say(true, T("o jogo prendeu: olhe as fitas, a altura e as rodas. Escolha de novo para soltar", "the game tied it: look at the straps, the height and the wheels. Pick it again to release"));
}
static void watchGameTie() {
    if (!g_tied.cargo.valid()) return;
    if (!exists(g_tied.cargo) || !exists(g_tied.carrier)) return forgetGameTie("something is gone");
    if (g_tied.until) {
        if (!isGameTied(g_tied.cargo, g_tied.carrier)) {
            forgetGameTie("released a moment later");
            return say(true, T("soltei", "released"));
        }
        if (GetTickCount64() < g_tied.until) return;
        g_tied.until = 0;
        g_tied.stuck = true;
        say(false, "game tie: the game did not let go");
        return say(true, T("o jogo não soltou: escolha de novo", "the game didn't let go: pick it again"));
    }
    if (!g_tied.stuck && PED::IS_PED_IN_VEHICLE(player(), g_tied.cargo, FALSE, FALSE, FALSE)) {
        if (releaseGameTie("the player got in")) say(true, T("soltei", "released"));
        return;
    }
    const ULONGLONG now = GetTickCount64();
    if (now < g_tied.next) return;
    g_tied.next = now + (g_tied.told < 3 ? 2500 : 10000);
    if (!isGameTied(g_tied.cargo, g_tied.carrier)) return forgetGameTie("the game let go of it");
    if (++g_tied.told > 12) return;
    float height[2] = {}, along[2] = {};
    axlesOf(g_tied.cargo, height, along);
    say(false, "game tie: %.1f s, moved %.3f m from where it stood, wheels %.3f and %.3f below, %.1f m/s", static_cast<double>(now - g_tied.since) / 1000, length(toLocal(g_tied.carrier, at(g_tied.cargo)) - g_tied.before.at),
        g_tied.rest[0] - height[0], g_tied.rest[1] - height[1], ENTITY::GET_ENTITY_SPEED(g_tied.carrier));
}
static bool looseOn(Vehicle truck) {
    Vehicle rider[8];
    const int count = ridersOf(truck, rider, 8);
    for (int i = 0; i < count; ++i) {
        const int index = hitchOf(rider[i]);
        if (index < 0 || g_hitches[index].way == WAY_GROUND) return true;
    }
    return false;
}
static bool floorOfRiders(Vehicle truck, float* height) {
    Vehicle rider[8];
    const int count = ridersOf(truck, rider, 8);
    float found = NO_FLOOR;
    for (int i = 0; i < count; ++i) {
        const int index = hitchOf(rider[i]);
        if (index < 0 || g_hitches[index].way == WAY_GROUND || g_hitches[index].floor == NO_FLOOR) return false;
        if (found != NO_FLOOR && fabsf(found - g_hitches[index].floor) > 0.01f) return false;
        found = found == NO_FLOOR ? g_hitches[index].floor : fminf(found, g_hitches[index].floor);
    }
    if (found != NO_FLOOR) *height = found - 0.01f;  // cair 1 cm é melhor do que começar por dentro
    return true;
}
static bool isHeld(Vehicle v) { return hitchOf(v) >= 0 || (v.valid() && v == g_tied.cargo); }

static void toggleHitch() {
    Vehicle carrier, riders[8];
    if (!carrierNear(&carrier)) return say(true, T("nenhum veículo em cima de outro por perto", "no vehicle on top of another nearby"));
    if (g_tied.cargo.valid() && g_tied.carrier == carrier) {
        if (releaseGameTie("from the list")) say(true, T("desengatado", "released"));
        return;
    }
    if (ENTITY::GET_ENTITY_SPEED(carrier) > 0.5f) return say(true, T("pare primeiro", "stop first"));
    const int count = ridersOf(carrier, riders, 8);
    int tied = 0, done = 0, taken = 0, failed = 0;
    for (int i = 0; i < count; ++i) tied += hitchOf(riders[i]) >= 0 ? 1 : 0;
    if (tied == count) {  // todos presos: solta
        for (int i = 0; i < count; ++i) {
            const int index = hitchOf(riders[i]);
            if (index >= 0) release(index, false);
        }
        return say(true, T("desengatado", "released"));
    }
    for (int i = 0; i < count; ++i) {
        if (g_leaving || !exists(carrier)) return;
        if (!exists(riders[i]) || hitchOf(riders[i]) >= 0) continue;
        if (ENTITY::IS_ENTITY_ATTACHED(riders[i])) ++taken;
        else if (ENTITY::GET_ENTITY_SPEED(riders[i]) < 0.5f && hitch(riders[i], carrier)) ++done;
        else ++failed;
    }
    if (g_leaving) return;
    if (failed) return say(true, T("não consegui prender: espere parar e tente de novo", "couldn't tie it: wait for it to stop and try again"));
    if (done) return say(true, T("engatado: pode dirigir", "tied down: you can drive"));
    if (taken) say(true, T("o jogo já prendeu esse veículo", "the game already holds this vehicle"));
}
// O veículo erguido: cada eixo sobe o que as rodas dele caíram, na direção de cima do próprio veículo.
static Pose liftedPose(const Hitch& h, const float drop[2]) {
    const float slope = (drop[0] - drop[1]) / (h.along[0] - h.along[1]), middle = drop[1] - h.along[1] * slope;
    const float a = atanf(slope), c = cosf(a), n = sinf(a);
    Pose p = h.base;
    p.front = plus(times(h.base.front, c), times(h.base.up, n));
    p.up = plus(times(h.base.up, c), times(h.base.front, -n));
    p.at = plus(h.base.at, times(h.base.up, middle));
    return p;
}
static void holdWheels(Hitch* h) {
    const ULONGLONG now = GetTickCount64();
    const int way = g_wheelMode;
    if (way != h->way) {
        h->way = way;
        h->since = now;
        h->look = now + 400;
        h->checked = false;
        for (int i = 0; i < 2; ++i) h->last[i] = h->lifted[i] = 0;
        VEHICLE::SET_DISABLE_SUPERDUMMY(h->cargo, TRUE);
        fasten(h, h->base, way == WAY_GROUND);
        say(false, "hitch: wheels held by way %d", way + 1);
    }
    if (way == WAY_LIFT) {  // a cada quadro, porque o jogo refaz a velocidade do veículo preso
        ENTITY::SET_ENTITY_VELOCITY(h->cargo, Vector3{0, 0, 0});
        VEHICLE::SET_VEHICLE_FORWARD_SPEED(h->cargo, 0.0f, FALSE);
        VEHICLE::RESET_VEHICLE_WHEELS(h->cargo, TRUE);
    }
    if (h->checked || !h->measured || now < h->look) return;
    h->look = now + 200;
    float height[2], along[2];
    if (!axlesOf(h->cargo, height, along)) return;
    // A queda é medida no próprio veículo: erguer não muda este número, e por isso ele nunca se soma ao anterior.
    float drop[2];
    bool still = true, differs = false;
    for (int i = 0; i < 2; ++i) {
        drop[i] = std::clamp(h->rest[i] - height[i], 0.0f, 0.3f);
        still = still && fabsf(drop[i] - h->last[i]) < 0.005f;
        differs = differs || fabsf(drop[i] - h->lifted[i]) > 0.01f;
        h->last[i] = drop[i];
    }
    if (way == WAY_LIFT && still && differs) {  // só com a roda parada de cair
        fasten(h, liftedPose(*h, drop), false);
        for (int i = 0; i < 2; ++i) h->lifted[i] = drop[i];
        say(false, "hitch: lifted %.3f front and %.3f rear", drop[0], drop[1]);
        return;
    }
    if (now - h->since < 4000) return;
    h->checked = true;
    say(false, "hitch: way %d, wheels %.3f front and %.3f rear below where they stood, lifted %.3f and %.3f, off the spot by %.3f m at %.1f m/s", way + 1, h->rest[0] - height[0], h->rest[1] - height[1],
        h->lifted[0], h->lifted[1], length(toLocal(h->carrier, at(h->cargo)) - h->spot), ENTITY::GET_ENTITY_SPEED(h->carrier));
}
// Vale também com o mod desligado: o que está preso continua preso na viagem.
static void watchHitches() {
    watchGameTie();
    const ULONGLONG now = GetTickCount64();
    for (int i = g_hitchCount - 1; i >= 0; --i) {
        Hitch& h = g_hitches[i];
        if (!exists(h.cargo) || !exists(h.carrier) || !ENTITY::IS_ENTITY_ATTACHED_TO_ENTITY(h.cargo, h.carrier)) {
            say(false, "hitch: no longer held");
            release(i, false);
            continue;
        }
        if (PED::IS_PED_IN_VEHICLE(player(), h.cargo, FALSE, FALSE, FALSE)) {
            release(i, true);
            say(true, T("desengatado", "released"));
            continue;
        }
        holdWheels(&h);
        if (now >= h.next) {
            h.next = now + 200;
            const float off = length(toLocal(h.carrier, at(h.cargo)) - h.spot);
            if (h.frozen && off > 0.3f + ENTITY::GET_ENTITY_SPEED(h.carrier) * 0.06f) {  // congelado, ele ficou para trás: vale só o freio de mão. A posição pode vir um quadro atrasada
                ENTITY::FREEZE_ENTITY_POSITION(h.cargo, FALSE);
                h.frozen = false;
                say(false, "hitch: frozen, it did not follow (%.2f m): handbrake only", off);
            }
        }
    }
}

// Livre para pôr um veículo? Nem outro veículo nem o jogador. Paredes não são vistas.
static bool placeFree(const Vector3& middle, float radius, Vehicle except) {
    const Vector3 me = at(player()) - middle;
    if (sqrtf(me.x * me.x + me.y * me.y) < radius + 1.0f) return false;
    Vehicle around[60];
    const int count = vehiclesNear(middle, radius + 8.0f, around, 60);
    for (int i = 0; i < count; ++i) {
        Box b;
        if (around[i] == except || around[i] == g_spare || !boxOf(around[i], &b)) continue;
        const Vector3 p = at(around[i]) - middle;
        if (fabsf(p.z) < 8.0f && sqrtf(p.x * p.x + p.y * p.y) < radius + (b.high.y - b.low.y) / 2) return false;
    }
    return true;
}
static const char* noRoom() { return T("sem espaço: afaste-se ou vá para um lugar aberto e plano", "no room: step away or go to an open, flat place"); }

// ---------- A tela de criar ----------
static volatile int g_pick = 0, g_body[std::size(CARRIERS)] = {};
static Vehicle g_shown;  // o último criado por esta tela: trocar a carroceria no menu muda ele na hora
static int g_shownAs = -1;
static bool waitPart(Vehicle v, uint32_t part) {
    for (int i = 0; i < 10; ++i) {
        if (g_leaving || !exists(v)) return false;
        if (partsOf(v).has(part)) return true;
        WAIT(100);
    }
    return false;
}
// A segunda carroceria só entra depois que a primeira aparece na lista do veículo.
static bool wearBody(Vehicle v, const Body& b) {
    const Parts now = partsOf(v);
    for (int i = 0; i < now.count; ++i)
        if (isCargo(now.id[i]) || (isBed(now.id[i]) && now.id[i] != b.first && now.id[i] != b.second)) removeVehiclePart(v, now.id[i]);
    if (b.second && now.has(b.second) && !now.has(b.first)) {  // a segunda já lá impede a primeira de entrar
        removeVehiclePart(v, b.second);
        WAIT(200);
        if (g_leaving || !exists(v)) return false;
    }
    for (const uint32_t part : {b.first, b.second}) {
        if (!part || partsOf(v).has(part)) continue;
        if (!addVehiclePart(v, part) || !waitPart(v, part)) return false;
    }
    if (!g_leaving) WAIT(100);
    return !g_leaving && exists(v) && partsOf(v).has(b.first);  // a segunda pode ter tomado o lugar da primeira
}
static void showBody(Vehicle v, int as) {
    const Carrier& c = CARRIERS[as];
    if (c.bodyCount == 0) return;
    const int body = std::clamp(static_cast<int>(g_body[as]), 0, c.bodyCount - 1);
    // A carga que já veio sai antes da peça dela: ao contrário, as caixas podem ficar na tela sem que nada as ache.
    Box whole;
    if (boxOf(v, &whole)) {
        // Só o que está preso nele ou no conjunto de carga: aqui o jogador não pediu para limpar nada.
        const Deck all{whole.low.y, whole.high.y, whole.low.z + 0.6f};
        Things load = thingsOn(v, all, true, true);
        for (int i = 0; i < 5 && load.count == 0 && cargoParts(v) > 0; ++i) {  // com peça de carga, os objetos chegam até 1,5 s depois
            WAIT(300);
            if (g_leaving || !exists(v)) return;
            load = thingsOn(v, all, i == 4, true);
        }
        int removed = 0, hidden = 0;
        if (load.foreign == 0) removeThings(load, &removed, &hidden);
        say(false, "create: %d cargo parts and %d things came with it, %d removed", cargoParts(v), load.count, removed);
        if (g_leaving || !exists(v)) return;
    }
    bool worn = wearBody(v, c.bodies[body]);
    if (!worn && !g_leaving && exists(v)) worn = wearBody(v, c.bodies[body]);  // às vezes a peça não entra de primeira
    if (g_leaving || !exists(v)) return;
    forgetDeck(v);
    noteOpen(v, false);
    char beds[120];
    bedNames(partsOf(v), beds, sizeof beds);
    say(false, "create: %s, %s: %s, %s", c.en, c.bodies[body].en, worn ? "on" : "refused", beds);
    if (!worn) return say(true, T("o jogo não aceitou essa carroceria: tente outra", "the game refused that body: try another"));
    say(true, "%s: %s", T(c.pt, c.en), T(c.bodies[body].pt, c.bodies[body].en));
    Box b;
    Deck deck;
    if (!boxOf(v, &b)) return;
    if (!deckNow(v, &deck)) deck = Deck{b.low.y, b.high.y, b.low.z + 0.9f};
    keepClear(v, deck, false);  // a carga que vier com a carroceria nova
}
static void changeBody() {
    if (!exists(g_shown) || g_shownAs != g_pick) return;
    if (length(at(g_shown) - at(player())) > 40.0f) return;
    if (g_ramp.truck == g_shown) dropRamp("the body changes");
    if (g_floor.truck == g_shown) dropFloor("the body changes");
    if (isLoaded(g_shown)) return say(true, T("tem um veículo em cima: tire ele antes de trocar", "there is a vehicle on top: move it before changing"));
    if (hiddenIndex(g_shown) >= 0) mendWhole(g_shown);
    if (g_leaving || !exists(g_shown)) return;
    showBody(g_shown, g_shownAs);
}
// De traseira para o jogador, com lugar para a rampa entre os dois. Ocupado em frente: tenta mais longe e para os lados.
static bool findRoom(float nearest, float radius, Vector3* where, float* heading) {
    const Ped me = player();
    const Vector3 from = at(me);
    for (const float turn : {0.0f, 0.5f, -0.5f, 1.0f, -1.0f, 1.6f, -1.6f})
        for (const float more : {0.0f, 5.0f, 10.0f}) {
            *heading = ENTITY::GET_ENTITY_HEADING(me) + turn;
            *where = plus(from, times(Vector3{-sinf(*heading), cosf(*heading), 0}, nearest + more));
            float ground = 0;
            if (placeFree(*where, radius, Vehicle{}) && groundAt(*where, &ground) && fabsf(ground - from.z) < 2.0f) return true;
        }
    return false;
}
static void createChosen() {
    if (inVehicle()) return say(true, T("saia do veículo primeiro", "get out of the vehicle first"));
    const int as = std::clamp(static_cast<int>(g_pick), 0, static_cast<int>(std::size(CARRIERS)) - 1);
    const Carrier& c = CARRIERS[as];
    const bool pickup = std::find(std::begin(PICKUPS), std::end(PICKUPS), c.model) != std::end(PICKUPS), semi = c.model == 0xFE29572E616C25ADull;
    // Às vezes ele já nasce com carga, e tirar a peça dela deixa as caixas na tela, fora de toda busca (2.2.0): cria outro, até vir vazio.
    for (int tries = 1;; ++tries) {
        Vector3 where;
        float heading;
        if (!findRoom(pickup ? 8.5f : semi ? 17.0f : 14.0f, semi ? 6.8f : pickup ? 3.2f : 5.0f, &where, &heading)) return say(true, "%s", noRoom());
        if (!makeOnGround(c.model, where, heading) || !exists(g_spare)) {
            dropSpare();
            return say(true, T("o jogo não criou o veículo, tente de novo", "the game didn't make the vehicle, try again"));
        }
        WAIT(300);
        if (g_leaving) return;
        if (!g_enabled) return dropSpare();
        if (!exists(g_spare)) return say(true, T("o jogo não criou o veículo, tente de novo", "the game didn't make the vehicle, try again"));
        const int load = cargoParts(g_spare);
        say(false, "create: try %d came with %d cargo parts", tries, load);
        if (load == 0 || tries == 8) break;
        if (!erase(g_spare)) WAIT(200);
        if (g_leaving) return;
        if (exists(g_spare)) break;  // o jogo não o apagou: fica com este
        g_spare = Vehicle{};
        WAIT(100);
        if (g_leaving || !g_enabled) return;
    }
    g_shown = g_last = g_spare;
    g_shownAs = as;
    remember(g_spare, true);
    g_spare = Vehicle{};
    if (c.bodyCount) showBody(g_shown, as);
    else say(true, "%s", T(c.pt, c.en));
}

// ---------- Página de testes ----------
enum TestKind { HEADER, BEHIND, AHEAD, THINGS, GAME_CARGO, SAVE, SAVED, GAME_LIST, EXAMINE, GAME_TIE, FLOOR, FLOOR_UP, FLOOR_DOWN };
struct Test {
    TestKind kind;
    Text name;
    uint64_t model;
};
static const uint64_t BLISTA = 0x2C2AED8CDC208C27ull, SANCHEZ = 0x10D323D555AC74DBull, BISON = 0x81BDC927EE9C8D03ull, HAULER = 0xA2D98D0BFF75BABBull;
static const Test TESTS[] = {
    {HEADER, {"Engate do jogo e piso firme", "The game's hitch and firm floor"}, 0},
    {EXAMINE, {"Examinar o caminhão mais perto", "Examine the nearest truck"}, 0},
    {GAME_TIE, {"Prender ou soltar do jeito do jogo", "Tie or release the game's way"}, 0},
    {FLOOR, {"Piso firme: pôr ou tirar", "Firm floor: put or remove"}, 0},
    {FLOOR_UP, {"Piso firme: subir 2 cm", "Firm floor: raise 2 cm"}, 0},
    {FLOOR_DOWN, {"Piso firme: descer 2 cm", "Firm floor: lower 2 cm"}, 0},
    {HEADER, {"Junto do último que criei", "With the last one I made"}, 0},
    {BEHIND, {"Carro atrás do último", "Car behind the last one"}, BLISTA},
    {BEHIND, {"Moto atrás do último", "Motorcycle behind the last one"}, SANCHEZ},
    {AHEAD, {"Veículo para puxar o último", "Vehicle to pull the last one"}, 0},
    {HEADER, {"Colocar em cima do último", "Put on the last one"}, 0},
    {THINGS, {"Qualquer coisa em cima", "Anything on top"}, 0},
    {GAME_CARGO, {"Carga do próprio jogo", "The game's own cargo"}, 0},
    {HEADER, {"Guardar para testar de novo", "Save to test again"}, 0},
    {SAVE, {"Salvar o veículo mais perto", "Save the nearest vehicle"}, 0},
    {SAVED, {"Criar o último que salvei", "Make the last one I saved"}, 0},
    {HEADER, {"Interface do jogo", "The game's interface"}, 0},
    {GAME_LIST, {"Abrir a lista do jogo", "Open the game's list"}, 0},
};
static bool g_testList;
static const uint64_t CRATE_S = 0xE6C230A9527076A7ull, CRATE_L = 0x632CAB6580A6B872ull, PALLET_A = 0x654055BCB50BDC50ull, PALLET_B = 0x4709D7087B8881F7ull, SOFA = 0xDC33C87AC4467886ull,
                      FRIDGE = 0x2D4518DA1B7A5A07ull, WASHER = 0xC7CC2F89739B3FA9ull, TYRES = 0x673F98097787B683ull, TYRE_PILE = 0xDC3BB4DB9D6F35B7ull, BARREL = 0xF3C2D20892EEA9C5ull,
                      PIPE = 0x72741832E73AD76Dull, GAS = 0x2872B7CBFD653CCEull, CAGE = 0x711B5C25E7ADD7D4ull, DUMPSTER = 0x562D22A2B2A59D6Aull;
static const uint64_t POOL[] = {CRATE_S, CRATE_L, PALLET_A, PALLET_B, SOFA, FRIDGE, WASHER, TYRES, TYRE_PILE, BARREL, PIPE, GAS, CAGE, DUMPSTER, SHEET};

static void createSaved() {
    if (inVehicle()) return say(true, T("saia do veículo primeiro", "get out of the vehicle first"));
    const Learned* l = g_lastSaved ? learned(g_lastSaved, false) : nullptr;
    if (!l) return say(true, T("salve um veículo antes", "save a vehicle first"));
    const Parts parts = l->parts;
    Vector3 where;
    float heading;
    if (!findRoom(16.0f, 6.5f, &where, &heading)) return say(true, "%s", noRoom());
    if (!makeOnGround(l->model, where, heading) || !exists(g_spare)) {
        dropSpare();
        return say(true, T("o jogo não criou o veículo, tente de novo", "the game didn't make the vehicle, try again"));
    }
    WAIT(300);
    if (g_leaving || !exists(g_spare)) return;
    dress(g_spare, parts.id, parts.count);
    if (g_leaving || !exists(g_spare)) return;
    g_last = g_spare;
    remember(g_spare, true);
    g_spare = Vehicle{};
    say(true, T("pronto", "ready"));
}
// "O último" também pode ser um caminhão da rua ou de outro menu: a prancha a até 8 m do jogador.
static void pickNearest() {
    Vehicle v;
    Deck deck;
    if (nearestDeck(8.0f, &v, &deck)) g_last = v;
}
// Um veículo atrás ou na frente do último, apontado para o mesmo lado.
static void makeBeside(uint64_t model, bool behind) {
    Box truck;
    pickNearest();
    if (!exists(g_last) || !boxOf(g_last, &truck)) return say(true, T("crie um caminhão ou uma carretinha antes", "make a truck or a trailer first"));
    const Vehicle last = g_last;
    if (!model) model = truck.high.y - truck.low.y > 9.0f ? HAULER : BISON;
    const float half = model == HAULER ? 3.6f : model == BISON ? 3.0f : model == SANCHEZ ? 1.2f : 2.3f;
    const Vector3 where = toWorld(last, Vector3{0, behind ? truck.low.y - 10.0f - half : truck.high.y + 2.0f + half, 0});
    if (!placeFree(where, half + 0.2f, last)) return say(true, "%s", noRoom());
    if (!makeOnGround(model, where, ENTITY::GET_ENTITY_HEADING(last))) {
        dropSpare();
        return say(true, T("o jogo não criou o veículo, tente de novo", "the game didn't make the vehicle, try again"));
    }
    remember(g_spare, true);
    g_spare = Vehicle{};
    say(true, T("pronto", "ready"));
}
static bool lastDeck(Deck* deck) {
    pickNearest();
    if (!exists(g_last)) {
        say(true, T("crie um caminhão ou uma carretinha antes", "make a truck or a trailer first"));
        return false;
    }
    if (g_ramp.truck == g_last && exists(g_ramp.sheet)) {
        say(true, T("recolha a rampa antes", "put the ramp away first"));
        return false;
    }
    if (deckNow(g_last, deck)) return true;
    say(true, T("o último está ocupado ou não tem prancha", "the last one is taken or has no flatbed"));
    return false;
}
static void putThings() {
    Deck deck;
    if (!lastDeck(&deck)) return;
    const Vehicle truck = g_last;
    const bool tie = g_tie;
    g_cleared.v = Vehicle{};  // senão a conferência do Limpar tira o que for posto agora
    float y = deck.front - 0.1f;
    int put = 0, failed = 0;
    uint64_t pick[std::size(POOL)];
    std::copy(std::begin(POOL), std::end(POOL), pick);
    static uint32_t seed = static_cast<uint32_t>(GetTickCount64());
    for (size_t i = std::size(POOL) - 1; i > 0; --i) {  // embaralha: cada vez vêm coisas diferentes
        seed = seed * 1664525u + 1013904223u;
        std::swap(pick[i], pick[(seed >> 16) % (i + 1)]);
    }
    for (const uint64_t model : pick) {
        if (put >= 5 || g_leaving) break;
        if (g_propCount >= static_cast<int>(std::size(g_props))) break;
        Object o{};
        if (!spawnObject(model, plus(at(truck), Vector3{0, 0, 30}), &o) || !exists(o)) {
            say(false, "things: the game didn't make 0x%016llX", static_cast<unsigned long long>(model));
            ++failed;
            continue;
        }
        g_props[g_propCount++] = o;
        ENTITY::FREEZE_ENTITY_POSITION(o, TRUE);
        Box b;
        if (g_leaving) return;
        if (!exists(truck) || !sizeOf(o, &b) || (put > 0 && y - (b.high.y - b.low.y) < deck.rear)) {
            erase(o);
            --g_propCount;
            if (!exists(truck)) return;
            continue;
        }
        const Vector3 spot{-(b.low.x + b.high.x) / 2, y - b.high.y, deck.height - b.low.z + 0.02f};
        if (tie) {
            ENTITY::FREEZE_ENTITY_POSITION(o, FALSE);
            ENTITY::ATTACH_ENTITY_TO_ENTITY(o, truck, -1, spot, Vector3{0, 0, 0}, FALSE, FALSE, TRUE, FALSE, 2);
        } else {
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(o, toWorld(truck, spot), FALSE, FALSE, FALSE, 0.0f);
            ENTITY::SET_ENTITY_ROTATION(o, ENTITY::GET_ENTITY_ROTATION(truck, 2), 2, TRUE);
            ENTITY::FREEZE_ENTITY_POSITION(o, FALSE);
        }
        say(false, "things: 0x%016llX, %.2f x %.2f x %.2f m, %s", static_cast<unsigned long long>(model), b.high.x - b.low.x, b.high.y - b.low.y, b.high.z - b.low.z, tie ? "tied" : "loose");
        y -= b.high.y - b.low.y + 0.15f;
        ++put;
    }
    forgetDeck(truck);
    if (put > 0) say(true, T("coloquei %d coisas em cima", "put %d things on it"), put);
    else say(true, failed > 0 ? T("o jogo não criou esses objetos", "the game didn't make those objects") : T("não couberam em cima", "they didn't fit on it"));
}
static void putGameCargo() {
    Deck deck;
    if (!lastDeck(&deck)) return;
    const ModelParts* m = modelParts(modelOf(g_last));
    if (!m || m->cargoCount == 0) return say(true, T("o jogo não tem carga para esse veículo", "the game has no cargo for this vehicle"));
    g_cleared.v = Vehicle{};
    static int next;
    const uint32_t part = m->cargo[next++ % m->cargoCount];
    const bool added = addVehiclePart(g_last, part) != FALSE;
    WAIT(300);
    if (g_leaving || !exists(g_last)) return;
    say(false, "game cargo: part %08X on 0x%016llX, added %d, has it now %d", part, key64(g_last), added ? 1 : 0, partsOf(g_last).has(part) ? 1 : 0);
    forgetDeck(g_last);
    say(true, added ? T("pus uma carga do jogo", "put a cargo of the game on it") : T("o jogo não aceitou essa carga", "the game refused that cargo"));
}
static void deleteTests(bool leaving) {
    for (int i = g_hitchCount - 1; i >= 0; --i)
        if (leaving || madeIndex(g_hitches[i].cargo) >= 0 || madeIndex(g_hitches[i].carrier) >= 0) release(i, true);
    g_cleared.v = g_shown = Vehicle{};
    if (g_tied.cargo.valid() && (leaving || madeIndex(g_tied.cargo) >= 0 || madeIndex(g_tied.carrier) >= 0)) releaseGameTie("deleting the tests");
    dropFloor("deleting the tests");
    if (!leaving) dropRamp("deleting the tests");
    int left = 0;
    for (int i = 0; i < g_propCount; ++i) erase(g_props[i]);
    g_propCount = 0;
    const Vehicle mine = ownVehicle();
    for (int i = g_madeCount - 1; i >= 0; --i) {
        if (!g_made[i].test) {
            if (leaving) letGo(g_made[i].v);
            continue;
        }
        if (exists(g_made[i].v) && g_made[i].v == mine) {
            if (leaving) letGo(g_made[i].v);
            ++left;
            continue;
        }
        erase(g_made[i].v);
        g_made[i] = g_made[--g_madeCount];
    }
    g_last = Vehicle{};
    if (!leaving) say(true, left ? T("apaguei tudo, menos o veículo em que você está", "deleted everything except the vehicle you are in") : T("apaguei tudo", "deleted everything"));
}
static void saveNearest() {
    Vehicle best = ownVehicle();
    if (!exists(best)) {
        Vehicle around[60];
        const Vector3 me = at(player());
        const int count = vehiclesNear(me, 25.0f, around, 60);
        float nearest = 6.0f;
        for (int i = 0; i < count; ++i) {
            Box b;
            if (!boxOf(around[i], &b) || fabsf(toLocal(around[i], me).z) > 5.0f) continue;
            const float d = distanceToBox(toLocal(around[i], me), b);
            if (d >= nearest) continue;
            nearest = d;
            best = around[i];
        }
    }
    if (!exists(best)) return say(true, T("chegue perto do veículo que quer salvar", "walk up to the vehicle you want to save"));
    const Parts parts = partsOf(best);
    Learned* l = parts.count > 0 ? learned(modelOf(best), true) : nullptr;
    if (!l) return say(true, T("não consegui salvar esse veículo", "couldn't save this vehicle"));
    Deck deck;
    l->flat = deckNow(best, &deck);
    l->chosen = true;
    l->parts = parts;
    g_lastSaved = l->model;
    writeSaves();
    char beds[120];
    bedNames(parts, beds, sizeof beds);
    say(false, "saved: 0x%016llX, flat %d, %d parts, %s", key64(best), l->flat ? 1 : 0, parts.count, beds);
    say(true, l->flat ? T("salvei esse veículo, com prancha", "saved this vehicle, with a flatbed") : T("salvei esse veículo, mas não vi prancha nele", "saved this vehicle, but saw no flatbed on it"));
}
static void runTest(int index) {
    if (index < 0 || index >= static_cast<int>(std::size(TESTS))) return;
    const Test& t = TESTS[index];
    switch (t.kind) {
        case BEHIND: makeBeside(t.model, true); break;
        case AHEAD: makeBeside(0, false); break;
        case THINGS: putThings(); break;
        case GAME_CARGO: putGameCargo(); break;
        case SAVE: saveNearest(); break;
        case SAVED: createSaved(); break;
        case EXAMINE: examine(); break;
        case GAME_TIE: toggleGameTie(); break;
        case FLOOR: toggleFloor(); break;
        case FLOOR_UP: moveFloor(0.02f); break;
        case FLOOR_DOWN: moveFloor(-0.02f); break;
        case GAME_LIST:
            g_testList = true;
            if (menuOpen()) say(true, T("feche o menu para ver a lista", "close the menu to see the list"));
            break;
        default: break;
    }
}

// ---------- Opções, em CarTransport.ini, ao lado do mod ----------
struct Action {
    Text name, help;
};
// O nome só aparece na página de testes: para jogar, as ações ficam na lista do E.
static const Action LIST[ACTIONS] = {
    {{"Abrir ou fechar a tampa", "Open or close the tailgate"}, {"A tampa mais perto, em qualquer veículo.", "The nearest tailgate, on any vehicle."}},
    {{"Criar ou recolher a rampa", "Create or put away the ramp"}, {"Na prancha mais perto.", "On the nearest flatbed."}},
    {{"Limpar o caminhão", "Clear the truck"}, {"O mais perto.", "The nearest one."}},
    {{"Engatar ou soltar o que está em cima", "Tie down or release what is on top"}, {"No caminhão mais perto.", "On the nearest truck."}},
};
static void readOptions() {
    const DWORD size = GetModuleFileNameW(g_module, g_ini, MAX_PATH);
    wchar_t* dot = size > 0 && size < MAX_PATH ? wcsrchr(g_ini, L'.') : nullptr;
    if (!dot || wcslen(dot) != 4) {
        g_ini[0] = 0;
        return;
    }
    wcscpy_s(dot, 5, L".ini");
    if (wcslen(g_ini) + 14 < MAX_PATH) {
        wcscpy_s(g_saves, g_ini);
        wcscpy_s(g_saves + (dot - g_ini), MAX_PATH - (dot - g_ini), L"-vehicles.txt");
    }
    wchar_t language[8] = L"";
    GetPrivateProfileStringW(L"options", L"language", L"en", language, 8, g_ini);
    g_portuguese = language[0] == L'p' || language[0] == L'P';
    g_wheelMode = std::clamp(static_cast<int>(GetPrivateProfileIntW(L"options", L"hold", 0, g_ini)), 0, WAYS - 1);
    g_testMenu = !PUBLIC && GetPrivateProfileIntW(L"options", L"test_menu", 0, g_ini) == 1;
    g_lockWanted = GetPrivateProfileIntW(L"options", L"lock_truck", 0, g_ini) == 1;
    g_debugShot = !PUBLIC && GetPrivateProfileIntW(L"options", L"debug_shot", 0, g_ini) == 1;
    if (g_testMenu || g_debugShot || GetPrivateProfileIntW(L"options", L"log", 0, g_ini) == 1) openLog();
    g_enabled = g_savedOn = GetPrivateProfileIntW(L"options", L"enabled", 0, g_ini) == 1;
}
static void writeOptions() {
    if (!g_ini[0]) return;
    const auto put = [](const wchar_t* name, wchar_t value) {
        const wchar_t text[2] = {value, 0};
        return WritePrivateProfileStringW(L"options", name, text, g_ini) != 0;
    };
    const bool saved = put(L"enabled", g_savedOn ? L'1' : L'0') && WritePrivateProfileStringW(L"options", L"language", g_portuguese ? L"pt" : L"en", g_ini) &&
                 put(L"hold", static_cast<wchar_t>(L'0' + g_wheelMode)) && (PUBLIC || put(L"debug_shot", g_debugShot ? L'1' : L'0')) &&
                 put(L"lock_truck", g_lockWanted ? L'1' : L'0');
    if (!saved) say(false, "could not save the options (error %lu)", GetLastError());
}
static void setEnabled(bool on) { g_enabled = on; }  // ao desligar, o laço tira a rampa

static const Text ENABLED_NAME = {"Mod ligado", "Enabled"};
static const Text ENABLED_HELP = {"A pé, atrás do caminhão: o Enter abre a lista com a tampa, a rampa, limpar e engatar. Desligado, o que estiver engatado continua preso.",
                                 "On foot, behind the truck: Enter opens the list with the tailgate, the ramp, clear and tie down. Off, what is tied down stays tied."};
static const Text LOCK_NAME = {"Travar o caminhão com a rampa", "Lock the truck with the ramp"};
static const Text LOCK_HELP = {"Com a rampa aberta, o caminhão não sai do lugar quando um carro sobe. Solta quando você assume o volante ou recolhe a rampa.",
                               "With the ramp out, the truck stays put when a car drives up. It is released when you take the wheel or put the ramp away."};
static const Text DEBUG_NAME = {"Debug", "Debug"};
static const Text SHOT_NAME = {"Print quando o Limpar falhar", "Screenshot when Clear fails"};
static const Text SHOT_HELP = {"Guarda um print e as anotações quando sobrar algo, ou quando o mod não achar nada para tirar. O print fica na pasta CarTransport-prints e as anotações em CarTransport-log.txt, ao lado do mod.",
                               "Keeps a screenshot and notes when something is left, or when the mod finds nothing to remove. The picture goes to the CarTransport-prints folder and the notes to CarTransport-log.txt, next to the mod."};
static const Text NOW_NAME = {"Tirar um print agora", "Take a screenshot now"};
static const Text NOW_HELP = {"Para quando o mod disser que limpou e você ainda vir algo em cima. Fique perto do caminhão, olhando para ele.",
                              "For when the mod says it is clear and you still see something on it. Stand near the truck, looking at it."};
static const Text WHEELS_NAME = {"Segurar as rodas", "Hold the wheels"};
static const Text WHEELS_HELP = {"1: ergue o veículo até as rodas encostarem no piso. 2: ele fica apoiado de verdade no piso; se o caminhão balançar, volte para o 1.", "1: lifts the vehicle until its wheels touch the deck. 2: it really rests on the deck; if the truck shakes, go back to 1."};
static const Text WHEELS[WAYS] = {{"Jeito 1", "Way 1"}, {"Jeito 2", "Way 2"}};
static const Text CREATE_PAGE = {"Criar veículo", "Create a vehicle"};
static const Text PICK_NAME = {"Veículo", "Vehicle"};
static const Text BODY_NAME = {"Carroceria", "Body"};
static const Text BODY_HELP = {"Troca na hora o último que você criou.", "Changes the last one you created right away."};
static const Text CREATE_NAME = {"Criar aqui perto", "Create it nearby"};
static const Text CREATE_HELP = {"Aparece de traseira para você. Use em um lugar aberto e plano.", "It appears with its rear towards you. Use it in an open, flat place."};
static const Text DELETE_NAME = {"Apagar tudo o que criei", "Delete everything I made"};
static const Text TIE_NAME = {"Amarrar o que eu colocar", "Tie what I put on"};
static const Text TIE_HELP = {"Ligado: preso ao caminhão. Desligado: solto em cima.", "On: attached to the truck. Off: loose on top."};
static const Text TESTS_NAME = {"Testes", "Tests"};
static const Text NEAREST_NAME = {"Sem a lista, no mais perto", "Without the list, on the nearest"};
static const char* const LANGUAGE_NAME = "Language / Idioma";
static const Text LANGUAGE_HELP = {"Os nomes do menu mudam na próxima vez que o jogo abrir.", "The menu's names change the next time the game starts."};

// ---------- Kerosene ----------
static KeroItem g_bodyRows[std::size(CARRIERS)];
static void KEROSENE_CALL onToggleK(void*, int32_t value) {
    setEnabled(g_savedOn = value != 0);
    writeOptions();
}
static void KEROSENE_CALL onEffectsOffK(void*, const KeroEventV1*) {  // "Turn Everything Off"
    const KeroseneApiV1* k = g_kerosene;
    if (k && g_enabledRow) k->item_set_toggle(k->context, g_enabledRow, 0);
    setEnabled(false);
    g_allOff = true;
}
static void KEROSENE_CALL onActionK(void* user) { g_wants[static_cast<const Action*>(user) - LIST] = true; }
static void setWheels(int value) {
    g_wheelMode = std::clamp(value, 0, WAYS - 1);
    writeOptions();
}
static void setPick(int value) { g_pick = std::clamp(value, 0, static_cast<int>(std::size(CARRIERS)) - 1); }
static void setBody(int carrier, int value) {
    g_body[carrier] = value;
    if (carrier == g_pick) g_wantsBody = true;
}
static void KEROSENE_CALL onWheelsK(void*, int32_t value) { setWheels(value); }
static void KEROSENE_CALL onPickK(void*, int32_t value) {
    setPick(value);
    const KeroseneApiV1* k = g_kerosene;
    for (int i = 0; k && i < static_cast<int>(std::size(CARRIERS)); ++i)
        if (g_bodyRows[i]) k->item_set_visible(k->context, g_bodyRows[i], i == g_pick ? 1 : 0);
}
static void KEROSENE_CALL onBodyK(void* user, int32_t value) { setBody(static_cast<int>(static_cast<const Carrier*>(user) - CARRIERS), value); }
static void KEROSENE_CALL onCreateK(void*) { g_wantsCreate = true; }
static void KEROSENE_CALL onDeleteK(void*) { g_wantsDelete = true; }
static void KEROSENE_CALL onTieK(void*, int32_t value) { g_tie = value != 0; }
static void KEROSENE_CALL onTestK(void* user) { g_wantsTest = static_cast<int>(static_cast<const Test*>(user) - TESTS); }
static void setShot(bool on) {
    g_debugShot = on;
    writeOptions();
}
static void setLock(bool on) {
    g_lockWanted = on;  // o laço trava ou solta
    writeOptions();
}
static void KEROSENE_CALL onLockK(void*, int32_t value) { setLock(value != 0); }
static void KEROSENE_CALL onShotK(void*, int32_t value) { setShot(value != 0); }
static void KEROSENE_CALL onNowK(void*) { g_wantsShot = true; }
static void KEROSENE_CALL onLanguageK(void*, int32_t value) {
    g_portuguese = value == 1;
    writeOptions();
}

KEROSENE_ADDON_MANIFEST(MOD_ID, MOD_NAME_EN, MOD_VERSION, 3);

extern "C" {
KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_info(KeroseneAddonInfoV1* out) {
    out->abi_major = KEROSENE_ADDON_ABI_MAJOR;
    out->abi_minor = 3;
    snprintf(out->id, sizeof out->id, "%s", MOD_ID);
    snprintf(out->name, sizeof out->name, "%s", MOD_NAME_EN);
    snprintf(out->version, sizeof out->version, "%s", MOD_VERSION);
    return KEROSENE_OK;
}
KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_init(const KeroseneApiV1* api) {
    if (api->abi_major != KEROSENE_ADDON_ABI_MAJOR || !KEROSENE_API_HAS(api, item_set_visible)) return KEROSENE_UNSUPPORTED_ABI;
    void* c = api->context;
    readOptions();  // o idioma, antes de qualquer nome
    g_pick = 0;  // as listas da tela de criar começam no primeiro
    for (volatile int& body : g_body) body = 0;
    const KeroMenu page = api->menu_create(c, MOD_NAME);
    g_kerosene = api;
    g_enabledRow = api->add_toggle(c, page, ENABLED_NAME, ENABLED_HELP, g_enabled ? 1 : 0, onToggleK, nullptr);
    api->subscribe(c, KEROSENE_EVENT_EFFECTS_OFF, onEffectsOffK, nullptr);

    const KeroMenu create = api->menu_create(c, CREATE_PAGE);
    const char* names[std::size(CARRIERS)];
    for (size_t i = 0; i < std::size(CARRIERS); ++i) names[i] = T(CARRIERS[i].pt, CARRIERS[i].en);
    api->add_list(c, create, PICK_NAME, "", names, static_cast<uint32_t>(std::size(CARRIERS)), 0, onPickK, nullptr);
    for (size_t i = 0; i < std::size(CARRIERS); ++i) {
        const char* bodies[16];
        const int count = std::min(CARRIERS[i].bodyCount, 16);
        for (int k = 0; k < count; ++k) bodies[k] = T(CARRIERS[i].bodies[k].pt, CARRIERS[i].bodies[k].en);
        if (count > 0) g_bodyRows[i] = api->add_list(c, create, BODY_NAME, BODY_HELP, bodies, static_cast<uint32_t>(count), 0, onBodyK, const_cast<Carrier*>(&CARRIERS[i]));
        if (g_bodyRows[i] && i > 0) api->item_set_visible(c, g_bodyRows[i], 0);
    }
    api->add_action(c, create, CREATE_NAME, CREATE_HELP, onCreateK, nullptr);
    api->add_action(c, create, DELETE_NAME, "", onDeleteK, nullptr);
    api->add_link(c, page, CREATE_PAGE, CREATE_HELP, create);

    if constexpr (!PUBLIC) if (g_testMenu) {
        const KeroMenu tests = api->menu_create(c, TESTS_NAME);
        for (const Test& t : TESTS) {
            if (t.kind == HEADER) api->add_header(c, tests, t.name);
            else api->add_action(c, tests, t.name, "", onTestK, const_cast<Test*>(&t));
            if (t.kind == GAME_CARGO) api->add_toggle(c, tests, TIE_NAME, TIE_HELP, 1, onTieK, nullptr);
        }
        api->add_header(c, tests, NEAREST_NAME);
        for (const Action& a : LIST) api->add_action(c, tests, a.name, a.help, onActionK, const_cast<Action*>(&a));
        api->add_link(c, page, TESTS_NAME, "", tests);
    }
    api->add_toggle(c, page, LOCK_NAME, LOCK_HELP, g_lockWanted ? 1 : 0, onLockK, nullptr);
    const char* wheels[] = {WHEELS[0], WHEELS[1]};
    if constexpr (!PUBLIC) api->add_list(c, page, WHEELS_NAME, WHEELS_HELP, wheels, WAYS, g_wheelMode, onWheelsK, nullptr);
    static const char* const LANGUAGES[] = {"English", "Português"};
    api->add_list(c, page, LANGUAGE_NAME, LANGUAGE_HELP, LANGUAGES, 2, g_portuguese ? 1 : 0, onLanguageK, nullptr);
    if constexpr (!PUBLIC) {
        const KeroMenu debug = api->menu_create(c, DEBUG_NAME);
        api->add_toggle(c, debug, SHOT_NAME, SHOT_HELP, g_debugShot ? 1 : 0, onShotK, nullptr);
        api->add_action(c, debug, NOW_NAME, NOW_HELP, onNowK, nullptr);
        api->add_link(c, page, DEBUG_NAME, "", debug);
    }
    setEnabled(g_enabled);
    return KEROSENE_OK;
}
KEROSENE_EXPORT void KEROSENE_CALL kerosene_addon_shutdown(void) {
    g_kerosene = nullptr;
    for (KeroItem& row : g_bodyRows) row = 0;
    g_enabledRow = 0;
    g_enabled = false;
    g_allOff = true;
}
}

// ---------- ViceMenu, para quem não usa o Kerosene ----------
static void onToggleV(int, int, int value, void*) {
    setEnabled(g_savedOn = value != 0);
    writeOptions();
}
static void onActionV(int, int, int, void* user) { g_wants[static_cast<const Action*>(user) - LIST] = true; }
static void onWheelsV(int, int, int value, void*) { setWheels(value); }
static void onPickV(int, int, int value, void*) { setPick(value); }
static void onBodyV(int, int, int value, void* user) { setBody(static_cast<int>(static_cast<const Carrier*>(user) - CARRIERS), value); }
static void onCreateV(int, int, int, void*) { g_wantsCreate = true; }
static void onDeleteV(int, int, int, void*) { g_wantsDelete = true; }
static void onTieV(int, int, int value, void*) { g_tie = value != 0; }
static void onTestV(int, int, int, void* user) { g_wantsTest = static_cast<int>(static_cast<const Test*>(user) - TESTS); }
static void onLockV(int, int, int value, void*) { setLock(value != 0); }
static void onShotV(int, int, int value, void*) { setShot(value != 0); }
static void onNowV(int, int, int, void*) { g_wantsShot = true; }
static void onLanguageV(int, int, int value, void*) {
    g_portuguese = value == 1;
    writeOptions();
}
static void addPage() {
    const int page = menuPageAdd(g_module, MOD_NAME);
    const auto add = [page](int kind, const char* label, VhMenuCallback callback, int value, const char* options, void* user = nullptr) {
        VhMenuItem item{sizeof(VhMenuItem)};
        item.kind = kind;
        item.label = label;
        item.callback = callback;
        item.value = value;
        item.options = options;
        item.ctx = user;
        return menuItemAdd(page, &item);
    };
    add(VH_ITEM_TOGGLE, ENABLED_NAME, onToggleV, g_enabled ? 1 : 0, nullptr);
    if (g_kerosene) return;  // o resto está na página do Kerosene
    static char text[2000];
    const auto join = [](int count, auto name) {  // o menu copia o texto
        size_t n = 0;
        text[0] = 0;
        for (int i = 0; i < count && n < sizeof text - 60; ++i) n += snprintf(text + n, sizeof text - n, "%s%s", i ? "\n" : "", static_cast<const char*>(name(i)));
        return static_cast<const char*>(text);
    };
    add(VH_ITEM_CHOICE, PICK_NAME, onPickV, 0, join(static_cast<int>(std::size(CARRIERS)), [](int i) { return T(CARRIERS[i].pt, CARRIERS[i].en); }));
    for (const Carrier& c : CARRIERS) {
        if (c.bodyCount == 0) continue;
        char label[60];
        snprintf(label, sizeof label, "%s: %s", T(c.pt, c.en), static_cast<const char*>(BODY_NAME));
        add(VH_ITEM_CHOICE, label, onBodyV, 0, join(c.bodyCount, [&c](int i) { return T(c.bodies[i].pt, c.bodies[i].en); }), const_cast<Carrier*>(&c));
    }
    add(VH_ITEM_ACTION, CREATE_NAME, onCreateV, 0, nullptr);
    add(VH_ITEM_ACTION, DELETE_NAME, onDeleteV, 0, nullptr);
    add(VH_ITEM_TOGGLE, LOCK_NAME, onLockV, g_lockWanted ? 1 : 0, nullptr);
    if constexpr (!PUBLIC) add(VH_ITEM_CHOICE, WHEELS_NAME, onWheelsV, g_wheelMode, join(WAYS, [](int i) { return static_cast<const char*>(WHEELS[i]); }));
    add(VH_ITEM_CHOICE, LANGUAGE_NAME, onLanguageV, g_portuguese ? 1 : 0, "English\nPortuguês");
    if constexpr (!PUBLIC) {
        add(VH_ITEM_TOGGLE, SHOT_NAME, onShotV, g_debugShot ? 1 : 0, nullptr);
        add(VH_ITEM_ACTION, NOW_NAME, onNowV, 0, nullptr);
        if (!g_testMenu) return;
        for (const Test& t : TESTS)
            if (t.kind != HEADER) add(VH_ITEM_ACTION, t.name, onTestV, 0, nullptr, const_cast<Test*>(&t));
        add(VH_ITEM_TOGGLE, TIE_NAME, onTieV, 1, nullptr);
        for (const Action& a : LIST) add(VH_ITEM_ACTION, a.name, onActionV, 0, nullptr, const_cast<Action*>(&a));
    }
}

// ---------- O Enter na traseira e a lista ----------
// Só o que serve para o caminhão em que o jogador está atrás.
struct Offers {
    int action[ACTIONS];
    const char* text[ACTIONS];
    int count = 0;
};
static void findOffers(Vehicle truck, Offers* out) {
    const auto add = [&](int action, const char* text) {
        if (out->count >= ACTIONS) return;
        out->action[out->count] = action;
        out->text[out->count++] = text;
    };
    Vector3 boot;
    bool measured = false;
    const bool withRamp = exists(g_ramp.sheet) && g_ramp.truck == truck, ghost = !withRamp && ghostGate(truck), gate = bootOf(truck, &boot) && !ghost, deck = deckSeen(truck, &measured) || ghost;
    if (withRamp) add(g_ramp.narrow ? GATE : RAMP, T("Recolher rampa", "Put ramp away"));
    else {
        if (gate && (isHauler(truck) || isPickup(truck))) {
            const bool open = isFlapOpen(truck);
            if (!isPickup(truck)) add(GATE, open ? T("Fechar tampa", "Close tailgate") : T("Abrir tampa", "Open tailgate"));
            else if (!open) add(GATE, T("Abrir tampa e rampa", "Open tailgate and ramp"));
            else add(GATE, g_refused == truck || (openIndex(truck) >= 0 && !isLoaded(truck)) ? T("Fechar tampa", "Close tailgate") : T("Criar rampa", "Create ramp"));  // como em toggleGate
        }
        if (deck && !isPickup(truck) && !isIn(NO_RAMP, modelOf(truck)) && (hasGate(truck) || !gate)) add(RAMP, T("Criar rampa", "Create ramp"));
        if (deck || isHauler(truck) || isPickup(truck)) add(CLEAR, T("Limpar", "Clear"));
    }
    Vehicle rider[8];
    const int riders = ridersOf(truck, rider, 8);
    int tied = 0;
    for (int i = 0; i < riders; ++i) tied += isHeld(rider[i]) ? 1 : 0;
    if (riders > 0) add(HITCH, tied == riders ? T("Soltar", "Release") : T("Engatar", "Tie down"));
}
// O aviso e a lista são desenhados pelo mod: o jogo só sabe mostrar a tecla dele, o Espaço, e aqui é o Enter.
// As teclas chegam por onKey, na linha do script; o laço usa cada aperto uma vez.
enum Press { UP = 1, DOWN = 2, CHOOSE = 4, BACK = 8 };
static int g_presses;
static ULONGLONG g_pressAt;
static bool g_onPad;  // o último a mexer foi o controle: o desenho mostra os botões dele
static void onKey(DWORD key, WORD, BYTE, BOOL, BOOL, BOOL wasDown, BOOL isUp) {
    if (isUp || wasDown) return;
    const ULONGLONG now = GetTickCount64();
    if (now - g_pressAt > 250) g_presses = 0;
    g_pressAt = now;
    if (key < VK_GAMEPAD_A || key > VK_GAMEPAD_RIGHT_THUMBSTICK_LEFT) g_onPad = false;
    switch (key) {
        case VK_RETURN: g_presses |= CHOOSE; break;
        case VK_UP: g_presses |= UP; break;
        case VK_DOWN: g_presses |= DOWN; break;
        case VK_CONTROL: case VK_LCONTROL: case VK_RCONTROL: case VK_BACK: case VK_ESCAPE: g_presses |= BACK; break;
        case VK_GAMEPAD_A: g_onPad = true; g_presses |= CHOOSE; break;
        case VK_GAMEPAD_B: g_onPad = true; g_presses |= BACK; break;
        case VK_GAMEPAD_DPAD_UP: g_onPad = true; g_presses |= UP; break;
        case VK_GAMEPAD_DPAD_DOWN: g_onPad = true; g_presses |= DOWN; break;
        default: break;
    }
}
// Medidas em alturas da janela, para ficar igual em qualquer monitor. 2: Bahnschrift Bold Condensed, a mais parecida com a do jogo.
static const int FONT = 2;
static float windowAspect() {
    static float aspect = 16.0f / 9.0f;
    const HWND window = GetForegroundWindow();
    DWORD owner = 0;
    RECT r;
    if (window && GetWindowThreadProcessId(window, &owner) && owner == GetCurrentProcessId() && GetClientRect(window, &r) && r.right > 0 && r.bottom > 0)
        aspect = static_cast<float>(r.right) / static_cast<float>(r.bottom);
    return aspect;
}
static void upper(const char* from, char* to, size_t cap) {
    size_t n = 0;
    for (bool accent = false; *from && n + 1 < cap; ++from) {
        unsigned char c = static_cast<unsigned char>(*from);
        if (accent ? c >= 0xA0 && c <= 0xBE && c != 0xB7 : c >= 'a' && c <= 'z') c = static_cast<unsigned char>(c - 0x20);  // à a þ, em UTF-8
        accent = c == 0xC3;
        to[n++] = static_cast<char>(c);
    }
    to[n] = 0;
}
static float widthOf(const char* text, float size, float aspect) { return getTextWidthFont(text, size, FONT) * aspect; }
// y é o meio da linha.
static void putWords(const char* text, float x, float y, float size, float aspect, int align) {
    const float edge = 0.0013f, top = y - size / 2;
    for (int i = 0; i < 4; ++i) drawTextFont(text, (x + (i & 1 ? edge : -edge)) / aspect, top + (i & 2 ? edge : -edge), size, 0x000000D0u, align, FONT);
    drawTextFont(text, x / aspect, top, size, 0xFFFFFFFFu, align, FONT);
}
static void putShape(float x, float y, float w, float h, float round, float aspect, uint32_t colour) {  // cantos redondos; x, y é o meio
    float xy[32];
    for (int i = 0; i < 16; ++i) {
        const float angle = (static_cast<float>(i / 4) + static_cast<float>(i % 4) / 3.0f) * 1.5707963f;
        const float sx = i / 4 == 0 || i / 4 == 3 ? 1.0f : -1.0f, sy = i / 4 < 2 ? 1.0f : -1.0f;
        xy[i * 2] = (x + sx * (w / 2 - round) + cosf(angle) * round) / aspect;
        xy[i * 2 + 1] = y + sy * (h / 2 - round) + sinf(angle) * round;
    }
    drawPoly(xy, 16, colour);
}
static float keyWidth(const char* key, float aspect) { return std::max(0.029f, widthOf(key, 0.021f, aspect) + 0.016f); }
static void putKey(const char* key, float middle, float y, float aspect) {
    const float w = keyWidth(key, aspect);
    putShape(middle, y, w + 0.003f, 0.032f, 0.0065f, aspect, 0x000000D0u);
    putShape(middle, y, w, 0.029f, 0.005f, aspect, 0xFFFFFFFFu);
    drawTextFont(key, middle / aspect, y - 0.0105f, 0.021f, 0x141414FFu, 1, FONT);
}
// Embaixo, à direita, uma linha acima de onde o jogo põe os avisos dele, para os dois caberem.
static void drawPromptLine(const char* text, const char* key) {
    const float aspect = windowAspect(), right = aspect - 0.05f, y = 0.92f, w = keyWidth(key, aspect);
    char words[64];
    upper(text, words, sizeof(words));
    putKey(key, right - w / 2, y, aspect);
    putWords(words, right - w - 0.010f, y, 0.029f, aspect, 2);
}
static const uint32_t LIST_BLOCK = VH_BLOCK_KEYBOARD | VH_BLOCK_PAD_NAV | VH_BLOCK_MOUSE;
static struct {
    bool open = false, test = false;
    Vehicle truck;
    Offers rows;
    int row = 0, owner = 0;
    ULONGLONG usedAt = 0;
} g_list;
static bool g_promptOn;
static Vehicle g_promptTruck;
static ULONGLONG g_promptAfter;
static void dropPrompt() { g_promptOn = false; }
static ULONGLONG g_closedAt;
// A tecla que fechou a lista não chega ao jogo enquanto continuar apertada, por até meio segundo.
static void holdClosingKey() {
    if (g_closedAt == 0) return;
    bool held = false;
    for (const int key : {VK_RETURN, VK_CONTROL, VK_BACK, VK_ESCAPE}) held = held || (GetAsyncKeyState(key) & 0x8000);
    VhPad pad{};
    held = held || (getPadState(&pad) && (pad.buttons & 0x3000));  // A e B
    if (!held || GetTickCount64() - g_closedAt > 500) g_closedAt = 0;
    else blockGameInput(VH_BLOCK_KEYBOARD | VH_BLOCK_PAD_NAV);
}
static void closeList(const char* why) {
    if (g_list.open) say(false, "list: closed, %s", why);
    if (g_list.owner) inputOwnerPop(g_list.owner);
    if (g_list.open) {
        g_closedAt = GetTickCount64();
        blockGameInput(LIST_BLOCK);  // neste quadro; depois é holdClosingKey
    }
    g_list.owner = 0;
    g_list.open = false;
    g_promptAfter = GetTickCount64() + 500;
}
static bool openList(Vehicle truck, const Offers& rows, bool test) {
    dropPrompt();
    closeList("another one");
    if (rows.count == 0) return false;
    // Com a lista aberta o teclado, a cruz do controle e os cliques não chegam ao jogo; a câmera continua.
    g_list.owner = inputOwnerPush(g_module, MOD_NAME, 0);  // só a vez; quem bloqueia é watchList, quadro a quadro: se o script parar, o bloqueio acaba
    if (!g_list.owner) say(false, "list: no input owner");
    g_list.open = true;
    blockGameInput(LIST_BLOCK);  // já no quadro em que abre
    g_list.test = test;
    g_list.truck = truck;
    g_list.rows = rows;
    g_list.row = 0;
    g_list.usedAt = GetTickCount64();
    g_presses = 0;  // o aperto que abriu a lista não escolhe nela
    say(false, "list: open, %d rows", rows.count);
    return true;
}
static void drawList() {
    const float aspect = windowAspect(), left = aspect / 2 + 0.115f, middle = aspect / 2 + 0.068f;
    for (int i = 0; i < g_list.rows.count; ++i) {
        const bool marked = i == g_list.row;
        const float y = 0.372f + static_cast<float>(i) * 0.040f;
        char words[96];
        upper(g_list.rows.text[i], words, sizeof(words));
        if (marked) putKey(g_onPad ? "A" : "Enter", middle, y, aspect);
        else {
            putShape(middle, y, 0.0165f, 0.0165f, 0.008f, aspect, 0x000000D0u);
            putShape(middle, y, 0.0135f, 0.0135f, 0.0065f, aspect, 0xFFFFFFFFu);
        }
        putWords(words, left, y, marked ? 0.030f : 0.025f, aspect, 0);
    }
    drawPromptLine(T("Voltar", "Back"), g_onPad ? "B" : "Ctrl");
}
static void watchList(int pressed) {
    if (!g_list.open) return;
    if (inVehicle() || ENTITY::IS_ENTITY_DEAD(player())) return closeList("the player can't use it");
    if (menuOpen() || (g_list.owner && !inputOwnerIsTop(g_list.owner))) return closeList("another menu opened");
    if (!g_list.test && (!exists(g_list.truck) || length(at(player()) - at(g_list.truck)) > 15.0f)) return closeList("the truck is gone or far");
    const ULONGLONG now = GetTickCount64();
    if (pressed) g_list.usedAt = now;
    if (now - g_list.usedAt > 30000) return closeList("nobody used it");
    if (pressed & (UP | DOWN)) g_list.row = (g_list.row + (pressed & UP ? g_list.rows.count - 1 : 1)) % g_list.rows.count;
    else if (pressed & CHOOSE) {
        const int action = g_list.rows.action[g_list.row];
        say(false, "list: picked row %d, action %d", g_list.row, action);
        const bool test = g_list.test;
        closeList("picked");
        if (test) return say(true, T("escolhida: %s", "picked: %s"), g_list.rows.text[g_list.row]);
        g_target = g_list.truck;
        g_wants[action] = true;
        return;
    } else if (pressed & BACK) return closeList("the player went back");
    blockGameInput(LIST_BLOCK);
    drawList();
}
// O nome no aviso. Prancha: a carreta puxada por um cavalo, sem lugar de motorista. Caminhão com prancha continua caminhão.
static const char* kindName(Vehicle v) {
    if (isPickup(v)) return T("Caminhonete", "Pickup");
    const uint64_t model = modelOf(v);
    if (isGroundGate(v) || isIn(NO_RAMP, model) || model == 0x36A5593334CF0B3Aull) return T("Carretinha", "Trailer");  // as de fazenda e de barco também
    if (model == 0xFE29572E616C25ADull || ENTITY::GET_ENTITY_BONE_INDEX_BY_NAME(v, joaat("seat_dside_f")) < 0) return T("Prancha", "Flatbed");
    return T("Caminhão", "Truck");
}
// O caminhão em cuja traseira o jogador está, a pé.
static bool rearNear(Vehicle* out) {
    if (inVehicle()) return false;
    Vehicle around[60];
    const Vector3 me = at(player());
    const int count = vehiclesNear(me, SCAN_RADIUS, around, 60);
    float best = 2.5f;
    bool found = false, measured = false;
    for (int i = 0; i < count; ++i) {
        Box b;
        if (!boxOf(around[i], &b)) continue;
        const Vector3 p = toLocal(around[i], me);
        const Box rear{Vector3{b.low.x, b.low.y, b.low.z}, Vector3{b.high.x, b.low.y + 0.5f, b.high.z}};
        const float d = distanceToBox(p, rear);
        if (d >= best || p.z < b.low.z - 1.0f || p.z > b.high.z + 1.0f || ENTITY::GET_ENTITY_SPEED(around[i]) > STILL) continue;
        if (!isHauler(around[i]) && !isPickup(around[i]) && !(b.high.y - b.low.y >= 4.0f && deckSeen(around[i], &measured))) continue;
        bool riding = false;  // a caminhonete em cima do caminhão também tem traseira: vale a de quem leva
        for (int k = 0; k < count && !riding; ++k) riding = isRiding(around[i], around[k]);
        if (riding) continue;
        best = d;
        found = true;
        *out = around[i];
    }
    return found;
}
// Correndo, o A do controle é do jogo: o aviso só vale com o jogador parado ou quase.
static bool standing() { return ENTITY::GET_ENTITY_SPEED(player()) < 1.5f; }
static void watchPrompt(int pressed) {
    static ULONGLONG next, menuAt;
    static const char* name;
    const ULONGLONG now = GetTickCount64();
    if (menuOpen() || inputOwnerTop(nullptr, 0) != 0) menuAt = now;  // o Enter que fecha outro menu não abre a lista
    if (g_list.open || now < g_promptAfter || now - menuAt < 400) return dropPrompt();
    if (now >= next) {
        next = now + 300;
        const Vehicle before = g_promptTruck;
        Offers offers;
        const bool found = !ENTITY::IS_ENTITY_DEAD(player()) && standing() && rearNear(&g_promptTruck);
        if (found) findOffers(g_promptTruck, &offers);
        const bool show = offers.count > 0;
        if (show) name = kindName(g_promptTruck);
        if (show && (!g_promptOn || !(before == g_promptTruck))) {
            say(false, "prompt: %s, 0x%016llX", name, key64(g_promptTruck));
        }
        g_promptOn = show;
    }
    if (g_promptOn && !standing()) dropPrompt();  // a conferência acima é só a cada 300 ms
    if (!g_promptOn) return;
    if (pressed & CHOOSE) {
        Offers offers;
        if (exists(g_promptTruck)) findOffers(g_promptTruck, &offers);
        if (openList(g_promptTruck, offers, false)) return;
        dropPrompt();
        g_promptAfter = now + 1000;
        return say(true, T("a lista não abriu: aperte Enter de novo", "the list didn't open: press Enter again"));
    }
    blockGameKey(VK_RETURN);  // enquanto o aviso está na tela, o Enter é do mod
    drawPromptLine(name, g_onPad ? "A" : "Enter");
}

// ---------- O laço ----------
static void onUnload() {
    g_leaving = true;
    closeList("the mod is leaving");
    dropPrompt();
    releaseAll();
    releaseGameTie("the mod is leaving");
    dropFloor("the mod is leaving");
    dropRamp("the mod is leaving");
    dropSpare();
    letHeld();
    for (const auto& hidden : g_hidden)
        if (exists(hidden.v)) mendGate(hidden.v, isLoaded(hidden.v));
    deleteTests(true);
    g_madeCount = 0;
}
static void runAction(int action) {
    switch (action) {
        case GATE: toggleGate(); break;
        case RAMP: toggleRamp(); break;
        case CLEAR: clearTruck(); break;
        case HITCH: toggleHitch(); break;
        default: break;
    }
}
static void scriptMain() {
    if (!g_kerosene) readOptions();  // com ele, já foram lidas ao criar a página
    addPage();
    readSaves();
    say(false, "ready");
    ULONGLONG nextMade = 0, turn = GetTickCount64();
    for (;;) {
        const ULONGLONG now = GetTickCount64(), lastTurn = turn;
        turn = now;
        holdClosingKey();
        if (now >= nextMade) {
            nextMade = now + 1000;
            watchMade();
        }
        if (g_allOff) {
            g_allOff = false;
            releaseAll();
            releaseGameTie("everything off");
            g_cleared.v = Vehicle{};
        }
        watchHitches();
        watchShots();
        bool worked = false;
        if (g_wantsDelete) {  // também com o mod desligado
            g_wantsDelete = false;
            deleteTests(false);
        }
        if (g_enabled) {
            watchFloor();
            watchRamp();
            watchCleared();
            if (g_wantsCreate || g_wantsBody || g_wantsShot || g_wantsTest >= 0) {
                closeList("other work");
                dropPrompt();
            }
            if (g_wantsCreate) {
                createChosen();
                worked = true;
            } else if (g_wantsBody) {
                g_wantsBody = false;  // antes: outra troca durante esta também vale
                changeBody();
            } else if (g_wantsShot) {
                shootNow();
                worked = true;
            } else if (g_wantsTest >= 0) {
                if constexpr (!PUBLIC) runTest(g_wantsTest);
                worked = true;
            }
            for (int i = 0; i < ACTIONS && !worked; ++i)
                if (g_wants[i]) {
                    closeList("an action");
                    dropPrompt();
                    if (g_target.valid() && !exists(g_target)) say(true, T("o caminhão não está mais aqui", "the truck is no longer here"));
                    else runAction(i);
                    worked = true;
                }
            if (!worked) {
                if (g_testList && !menuOpen()) {  // com o F4 fechado, porque os dois usam as mesmas teclas
                    g_testList = false;
                    Offers rows;
                    for (; rows.count < ACTIONS; ++rows.count) {
                        rows.action[rows.count] = rows.count;
                        rows.text[rows.count] = LIST[rows.count].name;
                    }
                    if (!openList(Vehicle{}, rows, true)) say(true, T("a lista não abriu", "the list didn't open"));
                }
                const int pressed = now - lastTurn > 250 || GetTickCount64() - g_pressAt > 250 ? 0 : g_presses;  // aperto de antes de uma espera ou pausa não conta
                g_presses = 0;
                const bool wasOpen = g_list.open;
                watchList(pressed);
                watchPrompt(wasOpen ? 0 : pressed);  // um aperto vale uma vez
            }
        } else {
            for (const volatile bool& wanted : g_wants) worked = worked || wanted;
            worked = worked || g_wantsCreate || g_wantsBody || g_wantsShot || g_wantsTest >= 0;
            if (worked) say(true, T("ligue o mod primeiro", "turn the mod on first"));
            dropFloor("the mod was turned off");
            if (g_ramp.sheet.valid()) dropRamp("the mod was turned off");
            closeList("the mod was turned off");
            dropPrompt();
            returnGates();
            g_wantsBody = false;
        }
        if (worked || !g_enabled) g_presses = 0;
        if (worked) {  // apertos durante o trabalho não contam
            for (volatile bool& wanted : g_wants) wanted = false;
            g_wantsCreate = g_wantsShot = false;
            g_wantsTest = -1;
            g_target = Vehicle{};
        }
        WAIT(0);
    }
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = module;
        scriptRegister(module, scriptMain);
        keyboardHandlerRegister(onKey);
        unloadHandlerRegister(module, onUnload);
    } else if (reason == DLL_PROCESS_DETACH) {
        keyboardHandlerUnregister(onKey);
        scriptUnregister(module);
        if (g_file != INVALID_HANDLE_VALUE) CloseHandle(g_file);
        g_file = INVALID_HANDLE_VALUE;
    }
    return TRUE;
}
