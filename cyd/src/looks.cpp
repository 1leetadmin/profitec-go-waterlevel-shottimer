#include "looks.h"
#include "storage.h"
#include <esp_rom_crc.h>

namespace {
    Looks::Entry list[Looks::MAX];
    int n = 0;
    fs::FS* disk = nullptr;
    const char* dir = "";
    const size_t MAX_FILE = 1900000;            // the library's limit
    const size_t FLASH_ROOM = 64 * 1024;        // most the timer's own memory gives to looks

    File up;
    LookHead upHead;
    size_t upGot = 0;
    uint32_t upCrc = 0;

    // ticked looks end in .on, the others in .off
    String path(uint16_t num, bool on) { return String(dir) + "/" + num + (on ? ".on" : ".off"); }
    String tmpPath() { return String(dir) + "/new.tmp"; }

    const char* headProblem(const LookHead& h, size_t fileSize) {
        if(memcmp(h.magic, "E61L", 4)) return "This isn't a look file (.e61look)";
        if(h.ver != 1) return "This look needs newer timer software";
        if(!h.num || !h.name[0]) return "This look file has no number or name";
        if(h.size != fileSize || h.dataLen == 0 || h.picOff < sizeof(LookHead) || h.dataOff < sizeof(LookHead) ||
           h.picOff > h.size || h.picLen > h.size - h.picOff || h.dataOff > h.size || h.dataLen > h.size - h.dataOff)
            return "This look file is cut short. Add it again";
        return nullptr;
    }

    void put(const LookHead& h, bool on) {
        int i = 0;
        while(i < n && list[i].num < h.num) i++;
        if(i == n || list[i].num != h.num) {
            if(n >= Looks::MAX) return;
            memmove(&list[i + 1], &list[i], (n - i) * sizeof(list[0]));
            n++;
        }
        list[i].num = h.num; list[i].on = on; list[i].size = h.size; list[i].crc = h.crc;
        memcpy(list[i].name, h.name, 24); list[i].name[24] = 0;
    }

    void scan() {
        n = 0;
        disk = Storage::disk();
        if(!disk) return;
        dir = Storage::sdPresent() ? "/e61/looks" : "/looks";
        if(!disk->exists(dir)) disk->mkdir(dir);
        disk->remove(tmpPath());                // an upload that never finished
        File d = disk->open(dir);
        if(!d) return;
        for(File f = d.openNextFile(); f; f = d.openNextFile()) {
            LookHead h;
            String nm = f.name();
            bool on = nm.endsWith(".on");
            if((on || nm.endsWith(".off")) && f.read((uint8_t*)&h, sizeof(h)) == sizeof(h) &&
               !headProblem(h, f.size()) && nm.toInt() == h.num) put(h, on);
            f.close();
        }
        d.close();
    }

    size_t used() { size_t s = 0; for(int i = 0; i < n; i++) s += list[i].size; return s; }
}

namespace Looks {

void begin() {
    scan();
    Serial.printf("Looks: %s\r\n", room().c_str());
}
bool rescan() {
    Storage::sdRetry();
    scan();
    return onCard();
}
int count() { return n; }
const Entry& at(int i) { return list[i]; }
const Entry* find(uint16_t num) {
    for(int i = 0; i < n; i++) if(list[i].num == num) return &list[i];
    return nullptr;
}
bool onCard() { return disk && Storage::sdPresent(); }

String room() {
    String s = String(n) + (n == 1 ? " look" : " looks");
    if(!disk) return s + ", no storage";
    if(onCard()) return s + " on the microSD card (" + Storage::sdInfo() + ")";
    return s + " in the timer's own memory, " + (used() + 512) / 1024 + " of " + FLASH_ROOM / 1024 + " KB used";
}

String setOn(uint16_t num, bool on) {
    const Entry* e = find(num);
    if(!e) return "That look isn't on the timer";
    if(e->on == on) return "";
    if(!disk->rename(path(num, e->on), path(num, on))) return "Couldn't change it. Is the card still in?";
    const_cast<Entry*>(e)->on = on;
    return "";
}

String remove(uint16_t num) {
    const Entry* e = find(num);
    if(!e) return "";
    if(!disk->remove(path(num, e->on))) return "Couldn't delete it. Is the card still in?";
    int i = e - list;
    memmove(&list[i], &list[i + 1], (--n - i) * sizeof(list[0]));
    return "";
}

bool open(uint16_t num, File& f, LookHead& h) {
    const Entry* e = find(num);
    if(!e) return false;
    f = disk->open(path(num, e->on), "r");
    if(f && f.read((uint8_t*)&h, sizeof(h)) == sizeof(h) && !headProblem(h, f.size())) return true;
    if(f) f.close();
    return false;
}

bool verify(uint16_t num) {
    File f;
    LookHead h;
    if(!open(num, f, h)) return false;
    static uint8_t buf[1024];
    uint32_t c = 0;
    size_t got = 0;
    for(int k; (k = f.read(buf, sizeof(buf))) > 0; got += k) c = esp_rom_crc32_le(c, buf, k);
    f.close();
    return got == h.size - sizeof(h) && c == h.crc;
}

String uploadBegin(size_t about) {
    uploadAbort();
    if(!disk) return "There is nowhere to keep looks: put a microSD card in";
    if(about > MAX_FILE) return "This look file is too big";
    if(!onCard()) {
        // `about` includes a few hundred bytes of web form around the file
        if(used() + about > FLASH_ROOM + 512) return "No room left in the timer's own memory. Delete a look, or put a microSD card in";
        if(!Storage::makeRoom(about)) return "No room left in the timer's own memory. Put a microSD card in";
    }
    up = disk->open(tmpPath(), "w");
    if(!up) return "Couldn't write to the card. Is it still in?";
    upGot = 0;
    upCrc = 0;
    return "";
}

String uploadWrite(const uint8_t* d, size_t len) {
    if(!up) return "Upload stopped";
    if(upGot + len > MAX_FILE) return "This look file is too big";
    if(up.write(d, len) != len) return "The card is full or was taken out";
    size_t skip = 0;
    if(upGot < sizeof(LookHead)) {
        skip = min(len, sizeof(LookHead) - upGot);
        memcpy((uint8_t*)&upHead + upGot, d, skip);
    }
    upCrc = esp_rom_crc32_le(upCrc, d + skip, len - skip);
    upGot += len;
    return "";
}

String uploadEnd(uint16_t& num) {
    if(!up) return "Upload stopped";
    up.close();
    const char* why = upGot < sizeof(LookHead) ? "This isn't a look file (.e61look)" : headProblem(upHead, upGot);
    if(!why && upCrc != upHead.crc) why = "The look file is damaged. Add it again";
    const Entry* old = why ? nullptr : find(upHead.num);
    if(!why && !old && n >= MAX) why = "The timer holds 60 looks. Delete one first";
    if(why) { disk->remove(tmpPath()); return why; }
    bool on = old ? old->on : true;             // a replaced look stays ticked or unticked
    if(old) disk->remove(path(upHead.num, on));
    if(!disk->rename(tmpPath(), path(upHead.num, on))) { scan(); return "Couldn't save it. Is the card still in?"; }
    put(upHead, on);
    num = upHead.num;
    return "";
}

void uploadAbort() {
    if(!up) return;
    up.close();
    disk->remove(tmpPath());
}

}
