#include "../../audio/native/ha.h"
#include "../native/hs.h"
#include <assert.h>

int main(int argc, char **argv) {
    assert(argc == 3);
    HaSource *audio = ha_open("speech/tests/digits.wav", NULL, 0, 16000, 1);
    assert(audio);
    HsModel *model = hs_load(argv[1], argv[2]);
    assert(model);
    HsSession *s = hs_start(model, 16000);
    assert(s);
    hs_release(model);
    bool partial = false, first = false;
    for (;;) {
        HaBlock *block = ha_read(audio, 1600);
        assert(block);
        if (!block->size) {
            ha_drop(block);
            break;
        }
        int status = hs_accept(s, block->data, block->size);
        ha_drop(block);
        assert(status >= 0);
        const char *json = hs_result(s, status);
        if (status) {
            puts(json);
            if (strstr(json, "one zero zero zero one")) first = true;
        } else if (strstr(json, "one")) partial = true;
    }
    const char *tail = hs_result(s, 2);
    puts(tail);
    assert(first && partial && strstr(tail, "zero one eight zero three"));
    hs_cancel(s);
    assert(hs_accept(s, (const uint8_t *)"xx", 2) < 0);
    hs_drop(s);
    ha_free(audio);
}
