#include <assert.h>

#include <wire.h>

static void test_round_trip(void)
{
    uint8_t buf[4];
    encode_u32_be(buf, 0x01020304u);
    assert(buf[0] == 0x01u);
    assert(buf[1] == 0x02u);
    assert(buf[2] == 0x03u);
    assert(buf[3] == 0x04u);
    assert(decode_u32_be(buf) == 0x01020304u);
}

int main(void)
{
    test_round_trip();
    return 0;
}
