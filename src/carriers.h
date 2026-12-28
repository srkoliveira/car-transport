#pragma once
// Os veiculos e as carrocerias, medidos no jogo em 26/12/2026.
#include <stdint.h>
struct Body { const char *pt, *en; uint32_t first, second; };  // second: entra depois da primeira
struct Carrier { const char *pt, *en; uint64_t model; const Body* bodies; int bodyCount; };
static const Body BODIES_MULE[] = {{"Prancha 1", "Flatbed 1", 0x3AC0D668u, 0}, {"Prancha 2", "Flatbed 2", 0x553A8B5Bu, 0}, {"Prancha 3", "Flatbed 3", 0x61F0A4C7u, 0}, {"Prancha 4", "Flatbed 4", 0x8E1C7D1Eu, 0}, {"Prancha 5", "Flatbed 5", 0x9C44196Du, 0}, {"Prancha 6", "Flatbed 6", 0xE5AD64B7u, 0}, {"Com tampa 1", "With tailgate 1", 0xA79AC7F1u, 0}};
static const Body BODIES_IOTA[] = {{"Prancha 1", "Flatbed 1", 0x3AC0D668u, 0}, {"Prancha 2", "Flatbed 2", 0x61F0A4C7u, 0}, {"Prancha 3", "Flatbed 3", 0x8E1C7D1Eu, 0}};
static const Body BODIES_BIFF[] = {{"Prancha 1", "Flatbed 1", 0x0AE085D4u, 0}, {"Prancha 2", "Flatbed 2", 0x09C65B81u, 0}};
static const Body BODIES_BENSON[] = {{"Prancha 1", "Flatbed 1", 0x3AC0D668u, 0}, {"Com tampa 1", "With tailgate 1", 0xCD7864FAu, 0}};
static const Body BODIES_TIPTRUCK[] = {{"Prancha 1", "Flatbed 1", 0x553A8B5Bu, 0}, {"Prancha 2", "Flatbed 2", 0x61F0A4C7u, 0}, {"Prancha 3", "Flatbed 3", 0xE5AD64B7u, 0}, {"Prancha 4", "Flatbed 4", 0x0B85CC94u, 0}};
static const Body BODIES_RUBBLE[] = {{"Prancha 1", "Flatbed 1", 0x09C65B81u, 0}};
static const Body BODIES_MB210[] = {{"Prancha 1", "Flatbed 1", 0xA3429B65u, 0}};
static const Carrier CARRIERS[] = {
    {"Mule", "Mule", 0x2E5F37F8732E594Full, BODIES_MULE, 7},
    {"Iota", "Iota", 0x585D8E38D55ED8B4ull, BODIES_IOTA, 3},
    {"Biff", "Biff", 0xDDEF8843112B2F92ull, BODIES_BIFF, 2},
    {"Benson", "Benson", 0xB1AABBE379E6C06Bull, BODIES_BENSON, 2},
    {"Tipper", "Tipper", 0x81641535832FBD74ull, BODIES_TIPTRUCK, 4},
    {"Rubble", "Rubble", 0xA8E5B3B75595F855ull, BODIES_RUBBLE, 1},
    {"MB2-10", "MB2-10", 0x449A8943A9DA8B26ull, BODIES_MB210, 1},
    {"Wastelander", "Wastelander", 0x37BBC46694970469ull, nullptr, 0},
    {"Carreta de prancha", "Flatbed semi-trailer", 0xFE29572E616C25ADull, nullptr, 0},
    {"Carretinha gooseneck", "Gooseneck trailer", 0x524EE43F28963650ull, nullptr, 0},
    {"Carretinha de carro", "Car trailer", 0x1AE7FB9402B19C09ull, nullptr, 0},
    {"Carretinha de moto", "Motorcycle trailer", 0xDDAEB6DEB3F0CBDAull, nullptr, 0},
    {"Carretinha de quadriciclo", "Quad trailer", 0x2E6077A8514A5F6Cull, nullptr, 0},
    {"Carretinha Wyman", "Wyman trailer", 0x7B4E1D9F1CB85552ull, nullptr, 0},
    {"Bison", "Bison", 0x81BDC927EE9C8D03ull, nullptr, 0},
    {"Bison 1800", "Bison 1800", 0x090032E09079F6FEull, nullptr, 0},
    {"Bison 3800", "Bison 3800", 0x8F3AF4A6D6096AE5ull, nullptr, 0},
    {"Bison 900", "Bison 900", 0x9F29DF31FB88898Full, nullptr, 0},
    {"Bobcat XL", "Bobcat XL", 0x5003005B5D442414ull, nullptr, 0},
    {"Caracara 4x4", "Caracara 4x4", 0x72FF33CB56CBAFCBull, nullptr, 0},
    {"Contender", "Contender", 0xDEAC79748CD8CB2Cull, nullptr, 0},
    {"Declasse 500", "Declasse 500", 0xB9B9435DF4F32CE5ull, nullptr, 0},
    {"Kamacho", "Kamacho", 0x42DC813EB4C33611ull, nullptr, 0},
    {"Montagne", "Montagne", 0xF8725D4D916C3935ull, nullptr, 0},
    {"Rancher", "Rancher", 0xFDC2384703533C75ull, nullptr, 0},
    {"Rebel", "Rebel", 0xE6D023B848F1A02Cull, nullptr, 0},
    {"Reclaimer", "Reclaimer", 0x2C53994D504CB073ull, nullptr, 0},
    {"Reclaimer Classic", "Reclaimer Classic", 0x272CFEA2B47C0A26ull, nullptr, 0},
    {"Sandking 4 portas", "Sandking 4-door", 0x5414B212485DF7C9ull, nullptr, 0},
    {"Sandking XT", "Sandking XT", 0x0BC314DB3E5FF14Full, nullptr, 0},
    {"Slamvan", "Slamvan", 0xC5101D817A676095ull, nullptr, 0},
    {"Walton", "Walton", 0xB74B3DC9EF39491Eull, nullptr, 0},
    {"Yosemite", "Yosemite", 0x3A3B70BC9FAEDEE9ull, nullptr, 0},
    {"Yosemite 1500", "Yosemite 1500", 0x896C98E9E590C2EBull, nullptr, 0},
    {"Picador", "Picador", 0x0BF60E4074345147ull, nullptr, 0},
    {"Ganado", "Ganado", 0x65A46D35B8A9CFADull, nullptr, 0},
    {"Riata", "Riata", 0x1798B68C10F9C5D6ull, nullptr, 0},
    {"Riata Classic", "Riata Classic", 0xFD9FB6022CD2E727ull, nullptr, 0},
    {"Bison 4", "Bison 4", 0x6034E585C058FD02ull, nullptr, 0},
    {"Crawler", "Crawler", 0xAEBBE86DFF3FAC68ull, nullptr, 0},
};
// Caminhonetes: a tampa nao chega ao chao; ganham a rampa de moto.
static const uint64_t PICKUPS[] = {0x81BDC927EE9C8D03ull, 0x090032E09079F6FEull, 0x8F3AF4A6D6096AE5ull, 0x9F29DF31FB88898Full, 0x5003005B5D442414ull, 0x72FF33CB56CBAFCBull, 0xDEAC79748CD8CB2Cull, 0xB9B9435DF4F32CE5ull, 0x42DC813EB4C33611ull, 0xF8725D4D916C3935ull, 0xFDC2384703533C75ull, 0xE6D023B848F1A02Cull, 0x2C53994D504CB073ull, 0x272CFEA2B47C0A26ull, 0x5414B212485DF7C9ull, 0x0BC314DB3E5FF14Full, 0xC5101D817A676095ull, 0xB74B3DC9EF39491Eull, 0x3A3B70BC9FAEDEE9ull, 0x896C98E9E590C2EBull, 0x0BF60E4074345147ull, 0x65A46D35B8A9CFADull, 0x1798B68C10F9C5D6ull, 0xFD9FB6022CD2E727ull, 0x6034E585C058FD02ull, 0xAEBBE86DFF3FAC68ull};
// A tampa delas encosta no chao e nunca responde "aberta por completo".
static const uint64_t GROUND_GATES[] = {0x524EE43F28963650ull, 0x1AE7FB9402B19C09ull, 0x2E6077A8514A5F6Cull, 0xDDAEB6DEB3F0CBDAull, 0x7B4E1D9F1CB85552ull, 0x590D9A862B150F3Bull, 0x8AB3B730A31FA764ull};
// Parecem prancha para os raios, mas nao levam carro.
static const uint64_t NO_RAMP[] = {0xF3482F1C2BBA4F6Full, 0x8FFF5E427EB5B1CEull, 0xE629C6719A92536Full, 0x3D4C96A3B2BD14FEull, 0x5E5E5958D4AD69D2ull, 0xE9C20F736C4ECA84ull};
// Os outros que levam coisas, para a tecla da tampa e a limpeza.
static const uint64_t HAULERS[] = {0x2E5F37F8732E594Full, 0x585D8E38D55ED8B4ull, 0xDDEF8843112B2F92ull, 0xA8E5B3B75595F855ull, 0x449A8943A9DA8B26ull, 0xB1AABBE379E6C06Bull, 0x81641535832FBD74ull, 0x3F0D910B190DB6FCull, 0x37BBC46694970469ull, 0xFE29572E616C25ADull, 0x8FFF5E427EB5B1CEull, 0xE629C6719A92536Full, 0x36A5593334CF0B3Aull, 0xA3BA78A119B73731ull, 0xF3482F1C2BBA4F6Full};
