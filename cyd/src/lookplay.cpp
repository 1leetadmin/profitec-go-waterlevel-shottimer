#include "lookplay.h"
#include "looks.h"
#include "settings.h"
#include "shot.h"
#include "net.h"
#include <esp_ota_ops.h>
#include <esp_image_format.h>
#include <esp_partition.h>
#include <esp_rom_crc.h>
#include "lookdraw.h"

namespace {
    const uint32_t SECTOR = 4096;

    // last sector of the slot: what the copy just before it is
    struct Tag { char magic[4]; uint32_t num, fileCrc, len, crc, off; };

    const esp_partition_t* slot = nullptr;
    esp_partition_mmap_handle_t map = 0;
    uint16_t have = 0;              // look mapped and checked
    uint32_t haveCrc = 0;           // CRC of the file it came from
    uint16_t failed = 0;            // look that couldn't be used (not tried again until something changes)
    uint32_t failedCrc = 0;
    const char* why = "";
    bool released = false;

    // the copy being made
    fs::File src;
    Tag tag;
    uint32_t done = 0;
    bool copying = false;

    void unmap() {
        if(map) esp_partition_munmap(map);
        map = 0;
        have = 0;
    }

    // 27 KB, only held during a shot: the messages sent after one need the memory
    void freeBuffers() {
        using namespace LookDraw;
        free(chunkBuf[0]); free(chunkBuf[1]); free(inf);
        chunkBuf[0] = chunkBuf[1] = nullptr;
        inf = nullptr;
    }
    bool buffers() {
        using namespace LookDraw;
        if(!chunkBuf[0]) chunkBuf[0] = (uint8_t*)malloc(CHUNK_MAX);
        if(!chunkBuf[1]) chunkBuf[1] = (uint8_t*)malloc(CHUNK_MAX);
        if(!inf) inf = (tinfl_decompressor*)malloc(sizeof(tinfl_decompressor));
        if(chunkBuf[0] && chunkBuf[1] && inf) return true;
        freeBuffers();
        return false;
    }

    // use the copy in a slot if it is the wanted look and undamaged
    bool useCopy(const esp_partition_t* p, uint16_t num, uint32_t fileCrc) {
        Tag t;
        if(!p || esp_partition_read(p, p->size - SECTOR, &t, sizeof(t)) != ESP_OK) return false;
        if(memcmp(t.magic, "E61T", 4) || t.num != num || (fileCrc && t.fileCrc != fileCrc)) return false;
        if(!t.len || t.off % SECTOR || t.off > p->size - SECTOR || t.len > p->size - SECTOR - t.off) return false;
        const void* at = nullptr;
        unmap();
        if(esp_partition_mmap(p, t.off, t.len, ESP_PARTITION_MMAP_DATA, &at, &map) != ESP_OK) { map = 0; return false; }
        if(esp_rom_crc32_le(0, (const uint8_t*)at, t.len) != t.crc || !LookDraw::usable((const uint8_t*)at, t.len)) { unmap(); return false; }
        LookDraw::DATA = (const uint8_t*)at;
        have = num;
        haveCrc = t.fileCrc;
        return true;
    }

    void fail(uint16_t num, uint32_t crc, const char* reason) {
        if(src) src.close();
        copying = false;
        failed = num;
        failedCrc = crc;
        why = reason;
        Serial.printf("Look %u: %s\r\n", num, reason);
    }

    void startCopy(uint16_t num, LookHead& h) {
        unmap();
        slot = esp_ota_get_next_update_partition(nullptr);
        if(!slot || slot == esp_ota_get_running_partition()) return fail(num, h.crc, "No spare room for looks on this timer");
        uint32_t room = slot->size - SECTOR, need = (h.dataLen + SECTOR - 1) / SECTOR * SECTOR;
        // leave the firmware kept in that slot alone
        esp_image_metadata_t meta;
        esp_partition_pos_t pos = {slot->address, slot->size};
        uint32_t used = esp_image_get_metadata(&pos, &meta) == ESP_OK ? meta.image_len : 0;
        if(need > room || room - need < used) return fail(num, h.crc, "This look is too big for this timer");
        if(!src.seek(h.dataOff)) return fail(num, h.crc, "Couldn't read this look. Is the card still in?");
        memcpy(tag.magic, "E61T", 4);
        tag.num = num;
        tag.fileCrc = h.crc;
        tag.len = h.dataLen;
        tag.crc = 0;
        tag.off = room - need;
        done = 0;
        copying = true;
        if(esp_partition_erase_range(slot, slot->size - SECTOR, SECTOR) != ESP_OK) fail(num, h.crc, "Couldn't store this look");
    }

    // one sector per call: about 50 ms
    void copyStep() {
        static uint8_t buf[1024];
        if(done < tag.len) {
            if(esp_partition_erase_range(slot, tag.off + done, SECTOR) != ESP_OK) return fail(tag.num, tag.fileCrc, "Couldn't store this look");
            for(int i = 0; i < 4 && done < tag.len; i++) {
                size_t n = min((uint32_t)sizeof(buf), tag.len - done);
                if(src.read(buf, n) != n) return fail(tag.num, tag.fileCrc, "Couldn't read this look. Is the card still in?");
                tag.crc = esp_rom_crc32_le(tag.crc, buf, n);
                if(esp_partition_write(slot, tag.off + done, buf, n) != ESP_OK) return fail(tag.num, tag.fileCrc, "Couldn't store this look");
                done += n;
            }
            return;
        }
        src.close();
        copying = false;
        esp_partition_write(slot, slot->size - SECTOR, &tag, sizeof(tag));
        why = "";
        if(!useCopy(slot, tag.num, tag.fileCrc)) fail(tag.num, tag.fileCrc, *why ? why : "This look can't be drawn by this timer software");
        else Serial.printf("Look %u ready, %u KB\r\n", (unsigned)tag.num, (unsigned)(tag.len / 1024));
    }

    // ---- drawing ----
    LookDraw::Frame frames[2];
    int cur = 0;
    int shown = -1;

    void paint(TFT_eSPI& tft, LookDraw::Box r) {
        r = {max(r.x0, 0), max(r.y0, 0), min(r.x1, LookDraw::SW), min(r.y1, LookDraw::SH)};
        if(r.x1 <= r.x0 || r.y1 <= r.y0) return;
        tft.setAddrWindow(r.x0, r.y0, r.x1 - r.x0, r.y1 - r.y0);
        LookDraw::compose(r, frames[cur], [&](int, int x0, int x1, uint16_t* line) { tft.pushPixels(line, x1 - x0); });
    }

    LookDraw::Live liveNow(float t, int zone) {
        LookDraw::Live v;
        int target = Store::preset().targetS, ds = (int)(t * 10 + .001f);
        v.diff = ds - target * 10;
        v.tenths = Store::s.countdown && target ? abs(v.diff) : ds;
        v.target = target;
        // the last real shot; looked up only when the shot list has changed
        static uint32_t seen = 0;
        static int lastDs = -1;
        uint32_t end = Shot::lastShotEndMs() + Shot::historyCount();
        if(shown < 0 || end != seen) {
            seen = end;
            lastDs = -1;
            ShotRecord r;
            for(int i = 0; i < Shot::historyCount(); i++) if(Shot::history(i, r) && !r.flush) { lastDs = r.durationDs; break; }
        }
        v.last = lastDs;
        const char* words[] = {"Brewing", "Stop now", "Over"};
        v.status = Shot::state() == Shot::ARMING ? "Ready" : words[zone];
        return v;
    }
}

namespace LookPlay {

void loop() {
    if(released || Net::updating()) return;
    Shot::State s = Shot::state();
    if(s == Shot::RUNNING || s == Shot::ARMING) return;
    freeBuffers();
    if(copying) {
        if(tag.num == Store::s.look) return copyStep();
        src.close();                                // another look was picked meanwhile
        copying = false;
    }
    static uint32_t next = 0;
    if((int32_t)(millis() - next) < 0) return;
    next = millis() + 500;
    uint16_t num = Store::s.look;
    if(!num) { unmap(); failed = 0; why = ""; return; }
    const Looks::Entry* e = Looks::find(num);
    // same look, same file: nothing to do. With the card out the copy is all there is
    if(have == num && (!e || e->crc == haveCrc)) return;
    if(failed == num && (!e || e->crc == failedCrc)) return;
    failed = 0;
    why = "";
    uint32_t crc = e ? e->crc : 0;
    if(useCopy(esp_ota_get_next_update_partition(nullptr), num, crc) || useCopy(esp_ota_get_running_partition(), num, crc)) return;
    LookHead h;
    if(!e || !Looks::open(num, src, h)) return fail(num, crc, *why ? why : "This look isn't on the timer. Is the card still in?");
    if(*why) return fail(num, crc, why);
    startCopy(num, h);
}

void release() {
    released = true;
    if(src) src.close();
    copying = false;
    unmap();
}

bool ready() { return !released && have && have == Store::s.look; }
const char* problem() { return failed && failed == Store::s.look ? why : ""; }

bool draw(TFT_eSPI& tft, uint8_t* buf, bool first) {
    using namespace LookDraw;
    if(!ready()) return false;
    if(first) {
        if(!buffers()) return false;
        bgBuf = buf;
        useLook(0);
        shown = -1;
    }
    const Preset& p = Store::preset();
    float t = Shot::elapsedS(), w = Store::s.zoneWindowS;
    bool fixed = Store::s.zoneStyle == 1;
    int i = p.targetS || fixed ? moment(t, fixed ? p.greenEndS : p.targetS - w, p.targetS, fixed ? p.orangeEndS : p.targetS + w) : min(269, (int)(t * 10));
    int zone = zoneAt(i), next = cur ^ 1;
    if(!readFrame(1 + 2 * i, first ? -1 : frames[cur].slot, frames[next])) {
        failed = have;
        why = "This look file is damaged. Delete it and add it again";
        unmap();
        return false;
    }
    frames[next].live = liveNow(t, zone);
    int bg = LK[34 + zone];
    bool full = first || bg != curBg;
    useBg(bg);
    if(!full) changes(frames[cur], frames[next]);
    cur = next;
    shown = i;
    bool swap = tft.getSwapBytes();
    tft.setSwapBytes(true);
    tft.startWrite();
    if(full) paint(tft, {0, 0, SW, SH});
    else for(int k = 0; k < nDirt; k++) paint(tft, dirt[k]);
    tft.endWrite();
    tft.setSwapBytes(swap);
    return true;
}

}
