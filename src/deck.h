#pragma once
// Contas, raios e a medida da prancha. Trazido da 1.12, onde a medida funcionou no jogo no Mule, no Biff, no Rubble,
// no MB2-10 e na carreta. Quem inclui define say().
#include <cmath>
#include "natives.h"
#include "carriers.h"

static const int BOOT = static_cast<int>(0xB55E9119u);  // joaat("boot")
static const float SCAN_RADIUS = 20.0f;

// O piso de quem leva, visto dele mesmo: a borda de trás, até onde vai na frente e a altura.
struct Deck {
    float rear, front, height;
};
static Vector3 operator-(const Vector3& a, const Vector3& b) { return Vector3{a.x - b.x, a.y - b.y, a.z - b.z}; }
static float length(const Vector3& v) { return sqrtf(v.x * v.x + v.y * v.y + v.z * v.z); }
static float clamp1(float v) { return v > 1.0f ? 1.0f : v < -1.0f ? -1.0f : v; }

// Onde um veículo está e para onde aponta, visto de outro.
struct Pose {
    Vector3 at, right, front, up;
};
static int joaat(const char* name) {
    uint32_t h = 0;
    for (; *name; ++name) {
        h += static_cast<uint8_t>(*name);
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    h += h << 15;
    return static_cast<int>(h);
}
static Vector3 turnOf(const Pose& p) {
    return Vector3{asinf(clamp1(p.front.z)), atan2f(-p.right.z, p.up.z), atan2f(-p.front.x, p.front.y)};
}

struct Box {
    Vector3 low, high;
};
// GET_ENTITY_MODEL: a chave tem 64 bits.
static uint64_t modelOf(Vehicle v) { return vh::invoke<uint64_t>(0x6DEF2C9A2589560Cull, v); }
static bool boxOf(Vehicle v, Box* box) {
    const uint64_t model = modelOf(v);
    alignas(16) float low[4] = {}, high[4] = {};
    vh::invoke<void>(0x2FAB58182347222Aull, model, reinterpret_cast<Any>(low), reinterpret_cast<Any>(high));  // GET_MODEL_DIMENSIONS
    box->low = Vector3{low[0], low[1], low[2]};
    box->high = Vector3{high[0], high[1], high[2]};
    return high[1] - low[1] > 0.5f && high[1] - low[1] < 60.0f && low[2] > -10.0f && low[2] < 5.0f;
}

// ---------- Procurar ----------
static int vehiclesNear(const Vector3& from, float radius, Vehicle* out, int cap) {
    static Entity all[800];
    int count = worldGetAll(VH_WORLD_VEHICLES, all, 800);
    if (count > 800) count = 800;
    int found = 0;
    for (int i = 0; i < count && found < cap; ++i)
        if (ENTITY::DOES_ENTITY_EXIST(all[i]) && length(ENTITY::GET_ENTITY_COORDS(all[i], FALSE) - from) < radius) out[found++] = all[i];
    if (count <= 0) {  // sem a lista do ViceHook: só o mais perto
        const Vehicle v = VEHICLE::GET_CLOSEST_VEHICLE(from, radius, 0, 70);
        if (v.valid() && cap > 0) out[found++] = v;
    }
    return found;
}
template <size_t N>
static bool isIn(const uint64_t (&list)[N], uint64_t model) {
    for (const uint64_t m : list)
        if (m == model) return true;
    return false;
}
static bool isPickup(Vehicle v) { return isIn(PICKUPS, modelOf(v)); }
static bool isGroundGate(Vehicle v) { return isIn(GROUND_GATES, modelOf(v)); }
static bool isHauler(Vehicle v) { return isIn(HAULERS, modelOf(v)) || isGroundGate(v); }

// O carro está em cima do outro: dentro da área dele e com o fundo acima do fundo do outro.
static bool isOnTop(Vehicle cargo, Vehicle carrier) {
    Box c, t;
    if (!boxOf(cargo, &c) || !boxOf(carrier, &t)) return false;
    const Vector3 at = ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(carrier, ENTITY::GET_ENTITY_COORDS(cargo, FALSE));
    if (fabsf(at.x) > 1.3f || at.y < t.low.y - (isPickup(carrier) ? 0.9f : 0.0f)  // a moto sobra para trás da caçamba curta
        || at.y > t.high.y) return false;
    const float above = (at.z + c.low.z) - t.low.z;
    return above > 0.25f && above < 3.5f && at.z + c.low.z < t.high.z + 0.3f;  // o último: não é um andar de cima ou uma ponte
}


// ---------- Carregamento automático ----------
// Veículos com piso para levar outro. A dobradiça da traseira (osso "boot") fica na borda e na altura desse piso.
static const uint64_t PLATFORMS[] = {
    0x37BBC46694970469ull,  // wastelander
    0x1AE7FB9402B19C09ull,  // trailercar
    0x524EE43F28963650ull,  // trailergooseneck
    0xDDAEB6DEB3F0CBDAull,  // trailermotorbike
    0x2E6077A8514A5F6Cull,  // quadtrailer
};
static bool isPlatform(Vehicle v) {
    const uint64_t model = modelOf(v);
    for (const uint64_t known : PLATFORMS)
        if (model == known) return true;
    return false;
}
static bool boneAt(Vehicle v, int name, Vector3* at) {
    const int index = ENTITY::GET_ENTITY_BONE_INDEX_BY_NAME(v, name);
    if (index < 0) return false;
    *at = ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(v, ENTITY::GET_WORLD_POSITION_OF_ENTITY_BONE(v, index));
    return true;
}
// Um raio entre dois pontos vistos do veículo. 1: bateu nele, em *at; 0: em nada; -1: em outra coisa.
static int probeLine(Vehicle v, const Vector3& from, const Vector3& to, int flags, Entity ignore, Vector3* at) {
    const int probe = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(v, from),
                                                                                 ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(v, to), flags, ignore, 7);
    alignas(16) int hit[4] = {};
    alignas(16) float end[4] = {}, normal[4] = {};
    alignas(16) Entity what{};
    SHAPETEST::GET_SHAPE_TEST_RESULT(probe, reinterpret_cast<Any>(hit), reinterpret_cast<Any>(end), reinterpret_cast<Any>(normal),
                                     reinterpret_cast<Any>(&what), FALSE);
    if ((hit[0] & 0xFF) == 0) return 0;
    if (what != v) {
        static int told;  // para saber o que cobre um caminhão: só as primeiras vezes
        if (told < 25 && what != ignore) {
            ++told;
            const bool real = what.valid() && ENTITY::DOES_ENTITY_EXIST(what);
            say(false, "ray: hit something else, exists %d, model 0x%016llX, vehicle %d", real ? 1 : 0, real ? static_cast<unsigned long long>(modelOf(what)) : 0ull,
                real && ENTITY::IS_ENTITY_A_VEHICLE(what) ? 1 : 0);
        }
        return -1;
    }
    *at = ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(v, Vector3{end[0], end[1], end[2]});
    return 1;
}
// De cima para baixo, no ponto x, y do veículo: a altura em que bateu.
static int probeDown(Vehicle v, float x, float y, const Box& box, int flags, Entity ignore, float* z) {
    Vector3 at;
    const int hit = probeLine(v, Vector3{x, y, box.high.z + 0.5f}, Vector3{x, y, box.low.z + 0.1f}, flags, ignore, &at);
    if (hit > 0) *z = at.z;
    return hit;
}
// Uma prancha é aberta: a 0,6 m do piso não há lateral, tampa nem baú. Uma grade baixa pode. A cabine não conta.
// Na picape a medida é a 0,35 m, porque a lateral de uma caçamba comum é mais baixa que a de um caminhão.
static bool isOpenDeck(Vehicle v, const Deck& deck, const Box& box, Entity ignore) {
    const float over = isPickup(v) ? 0.35f : 0.6f, level = deck.height + over, side = (box.high.x - box.low.x) / 2 + 0.2f, front = deck.front - 0.6f;
    const auto hits = [&](const Vector3& from, const Vector3& to) {
        Vector3 at;
        if (probeLine(v, from, to, 2, ignore, &at) <= 0 && probeLine(v, from, to, 511, ignore, &at) <= 0) return false;
        say(false, "not open: something at %.2f %.2f %.2f, %.2f m above the deck", at.x, at.y, at.z, over);
        return true;
    };
    for (int i = 0; i <= 4; ++i) {  // de lado a lado
        const float y = deck.rear + 0.2f + (front - deck.rear - 0.2f) * static_cast<float>(i) / 4.0f;
        if (hits(Vector3{-side, y, level}, Vector3{side, y, level})) return false;
    }
    for (const float x : {-0.8f, 0.0f, 0.8f})  // de trás para a frente
        if (hits(Vector3{x, box.low.y - 0.3f, level}, Vector3{x, front, level})) return false;
    return true;
}
// Procura uma prancha: um trecho plano e baixo, de 3 m ou mais (2 m nas picapes), que começa na traseira e acaba numa cabine (ou é quase o
// veículo todo, como numa carretinha). Cada carroceria é medida, porque o mesmo modelo pode vir com baú ou com prancha.
static int g_lastHits;  // quantos raios acertaram o próprio veículo na última medida
static bool measureDeck(Vehicle v, Deck* deck, Entity ignore) {
    static const float STEP = 0.2f, NOTHING = -100.0f, COVERED = -200.0f;
    static const int MOST = 110;
    Box box;
    if (!boxOf(v, &box)) return false;
    const float length = box.high.y - box.low.y;
    if (length < 4.0f || length > 20.0f) return false;
    // Já com carros em cima: onde eles tapam o piso, vale a altura do trecho livre ao lado.
    bool loaded = false;
    Vehicle around[40];
    const int nearby = vehiclesNear(ENTITY::GET_ENTITY_COORDS(v, FALSE), SCAN_RADIUS, around, 40);
    for (int i = 0; i < nearby && !loaded; ++i) loaded = !(around[i] == v) && !(around[i] == ignore) && isOnTop(around[i], v);
    float top[MOST];
    int rows = 0, hits = 0, others = 0;
    for (const int flags : {2, 511}) {  // 2: veículos; 511: tudo, se o jogo não aceitar o 2
        rows = hits = others = 0;
        for (float y = box.low.y + 0.05f; y < box.high.y && rows < MOST; y += STEP) {
            top[rows] = NOTHING;
            for (const float x : {-0.6f, 0.0f, 0.6f}) {  // o mais alto dos três: ignora um buraco no piso
                float z = 0;
                const int result = probeDown(v, x, y, box, flags, ignore, &z);
                if (result > 0) {
                    ++hits;
                    if (z > top[rows]) top[rows] = z;
                } else if (result < 0) {
                    ++others;
                    if (loaded && top[rows] == NOTHING) top[rows] = COVERED;
                }
            }
            ++rows;
        }
        if (hits > 0) break;
    }
    if (loaded) {
        float seen = NOTHING;
        for (int i = 0; i < rows; ++i) {  // de trás para a frente
            if (top[i] > NOTHING) seen = top[i];
            else if (top[i] == COVERED && seen > NOTHING) top[i] = seen;
        }
        seen = NOTHING;
        for (int i = rows - 1; i >= 0; --i) {  // e o que ficou tapado desde a borda de trás
            if (top[i] > NOTHING) seen = top[i];
            else if (top[i] == COVERED) top[i] = seen;
        }
    }
    int bestStart = 0, bestCount = 0;
    for (int start = 0; start < rows && box.low.y + 0.05f + static_cast<float>(start) * STEP < box.low.y + 1.0f; ++start) {
        if (top[start] <= NOTHING) continue;
        int count = 1;
        while (start + count < rows && fabsf(top[start + count] - top[start]) < 0.12f) ++count;
        if (count > bestCount) {
            bestStart = start;
            bestCount = count;
        }
    }
    float ahead = NOTHING;
    for (int i = bestStart + bestCount; i < rows; ++i)
        if (top[i] > ahead) ahead = top[i];
    const float run = static_cast<float>(bestCount) * STEP;
    const float height = bestCount > 0 ? top[bestStart] : 0.0f;
    const float above = height - box.low.z;
    // Com cabine na frente, o piso pode ser alto (Rubble: 1,74 m; Mule: 1,02 m). Sem cabine, mais baixo, para não ser um teto.
    // Uma carreta comprida, puxada por caminhão, tem o piso mais alto (trailers: 1,97 m); o teto de um baú desse tamanho passa de 3 m.
    g_lastHits = hits;
    const bool isLong = length > 9.0f;
    const bool behindCab = ahead > height + 0.4f && above < (isLong ? 2.3f : 2.0f);  // ou degrau e grade, na carreta
    const bool wholeLength = run > length * 0.8f && above < (isLong ? 2.3f : 1.6f);
    // O guincho Yankee tem a prancha mais comprida que a caixa do modelo: nela só cabem 2,80 m, e o resto passa para trás.
    const float least = isPickup(v) ? 2.0f : modelOf(v) == 0x3F0D910B190DB6FCull ? 2.4f : 3.0f;
    const bool good = run >= least && above > 0.25f && (behindCab || wholeLength);
    say(false, "measured 0x%016llX: %.2f m, %d rays on it, %d on something else; flat %.2f m at %.2f above ground, ahead %.2f: %s",
        static_cast<unsigned long long>(modelOf(v)), length, hits, others, run, above, ahead, good ? "good deck" : "no deck");
    if (!good) return false;
    deck->rear = box.low.y + 0.05f + static_cast<float>(bestStart) * STEP;
    deck->front = deck->rear + run - STEP;
    deck->height = height;
    return isOpenDeck(v, *deck, box, ignore);
}

// A altura do chão num ponto do mundo, procurada de 2 m acima dele. false: não achou.
static bool groundAt(Vector3 at, float* z) {
    alignas(16) float height[4] = {}, normal[4] = {};
    at.z += 2.0f;
    if (!MISC::GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD(at, reinterpret_cast<Any>(height), reinterpret_cast<Any>(normal))) return false;
    *z = height[0];
    return true;
}
