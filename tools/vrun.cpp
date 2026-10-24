// vrun: minimal headless runner for testing v32cc output on the real
// Vircon32 CPU core (ComputerSoftware/DesktopEmulator/ConsoleLogic).
//
//   vrun --bios BIOS.v32 --cart CART.v32 [--memc CARD] [--keys "10:A 14: 20:^>"] [-f frames] [-d count] [-a addr]
//   vrun prog.vbin [-f frames] [-d count] [-a addr]   prog.vbin: `assemble -b` output,
//                                              loaded as the BIOS ROM
// Runs until the CPU halts (or `frames` frames), then prints the first
// `count` RAM words as signed integers, one per line, and "STATUS halted|timeout".
// Word 0..3 of the BIOS image are the hardware-error vector (must be `hlt`s).
#include "V32Console.hpp"
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <fstream>
#include <vector>
using namespace V32;
int main(int argc, char** argv)
{
    Callbacks::ClearScreen = [](GPUColor){};
    Callbacks::DrawQuad = [](GPUQuad&){};
    Callbacks::SetMultiplyColor = [](GPUColor){};
    Callbacks::SetBlendingMode = [](int){};
    Callbacks::SelectTexture = [](int){};
    Callbacks::LoadTexture = [](int, void*){};
    Callbacks::UnloadCartridgeTextures = [](){};
    Callbacks::UnloadBiosTexture = [](){};
    Callbacks::LogLine = [](const std::string&){};
    Callbacks::ThrowException = [](const std::string& s){ fprintf(stderr, "vrun: %s\n", s.c_str()); exit(2); };
    const char *vbin = nullptr, *bios = nullptr, *cart = nullptr, *memc = nullptr, *keys = nullptr;
    int frames = 600, dump = 16, start = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-f") && i + 1 < argc) frames = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-d") && i + 1 < argc) dump = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-a") && i + 1 < argc) start = (int)strtol(argv[++i], nullptr, 0);
        else if (!strcmp(argv[i], "--bios") && i + 1 < argc) bios = argv[++i];
        else if (!strcmp(argv[i], "--cart") && i + 1 < argc) cart = argv[++i];
        else if (!strcmp(argv[i], "--memc") && i + 1 < argc) memc = argv[++i];
        else if (!strcmp(argv[i], "--keys") && i + 1 < argc) keys = argv[++i];
        else if (argv[i][0] != '-' && !vbin) vbin = argv[i];
        else { fprintf(stderr, "vrun: bad argument %s\n", argv[i]); return 2; }
    }
    if (!vbin && !(bios && cart)) {
        fprintf(stderr, "usage: vrun prog.vbin [-f frames] [-d count] [-a addr]\n"
                        "       vrun --bios BIOS.v32 --cart CART.v32 [-f frames] [-d count] [-a addr]\n");
        return 2;
    }
    static V32Console con;
    std::vector<V32Word> w;
    if (vbin) {
        std::ifstream in(vbin, std::ios::binary);
        if (!in) { fprintf(stderr, "vrun: cannot open %s\n", vbin); return 2; }
        char sig[8]; uint32_t n;
        in.read(sig, 8); in.read((char*)&n, 4);
        if (memcmp(sig, "V32-VBIN", 8)) { fprintf(stderr, "vrun: not a VBIN\n"); return 2; }
        w.resize(n);
        in.read((char*)w.data(), n * 4);
        con.BiosProgramROM.Connect(w.data(), n);
    } else {
        con.LoadBios(bios);
        con.LoadCartridge(cart);
        if (memc) {
            // a memory card file: created blank when missing, written back after the run
            if (std::ifstream(memc, std::ios::binary)) con.LoadMemoryCard(memc);
            else { con.CreateMemoryCard(memc); con.LoadMemoryCard(memc); }
        }
    }
    con.SetPower(true);
    int f = 0;
    // --keys "10:A 14: 20:^>" : from frame 10 hold A, from 14 nothing, from 20 up and right (< > ^ v S A B X Y L R)
    std::vector<std::pair<int, std::string>> script;
    for (const char *p = keys; p && *p;) {
        while (*p == ' ') p++;
        if (!*p) break;
        int at = (int)strtol(p, (char **)&p, 10);
        if (*p == ':') p++;
        std::string held;
        while (*p && *p != ' ') held += *p++;
        script.emplace_back(at, held);
    }
    if (keys) con.SetGamepadConnection(0, true);
    for (; f < frames && !con.IsCPUHalted(); f++) {
        for (auto &e : script) if (e.first == f) {
            const char *names = "<>^vSABXYLR";
            for (int b = 0; b < 11; b++)
                con.SetGamepadControl(0, (V32::GamepadControls)b, e.second.find(names[b]) != std::string::npos);
        }
        con.RunNextFrame();
    }
    if (memc && con.HasMemoryCard()) con.SaveMemoryCard();
    for (int i = 0; i < dump; i++) printf("%d\n", con.RAM.Memory[start + i].AsInteger);
    printf("STATUS %s\n", con.IsCPUHalted() ? "halted" : "timeout");
    return 0;
}
