#include <assert.h>
#include <string.h>

#include <draw_protocol/protocol.h>

static void test_frame(void)
{
    const uint8_t payload[] = {1u, 2u, 3u};
    uint8_t frame[64];
    size_t frame_length = 0u;
    assert(dg_protocol_encode_frame(
        frame,
        sizeof(frame),
        &frame_length,
        DG_MSG_C_HELLO,
        99u,
        payload,
        sizeof(payload)
    ) == TG_OK);
    DgProtocolHeader header;
    size_t required = 0u;
    assert(dg_protocol_peek_frame(frame, DG_PROTOCOL_HEADER_SIZE - 1u, &header, &required) ==
           TG_ERR_NOT_FOUND);
    assert(dg_protocol_peek_frame(frame, frame_length - 1u, &header, &required) == TG_ERR_NOT_FOUND);
    assert(required == frame_length);
    assert(dg_protocol_peek_frame(frame, frame_length, &header, &required) == TG_OK);
    assert(header.request_id == 99u);
}

static void test_requests(void)
{
    uint8_t encoded[1024];
    size_t length = 0u;

    DgCreateRoomRequest create;
    memset(&create, 0, sizeof(create));
    strcpy(create.room_name, "codec room");
    create.canvas_width = 48u;
    create.canvas_height = 16u;
    create.min_players = 1u;
    create.max_players = 8u;
    strcpy(create.allowed_glyphs, " #.");
    strcpy(create.prompt, "cat");
    assert(dg_protocol_encode_create_room(encoded, sizeof(encoded), &length, &create) == TG_OK);
    DgCreateRoomRequest decoded_create;
    assert(dg_protocol_decode_create_room(&decoded_create, encoded, length) == TG_OK);
    assert(strcmp(decoded_create.room_name, create.room_name) == 0);
    assert(decoded_create.canvas_width == create.canvas_width);

    DgDrawRequest draw;
    memset(&draw, 0, sizeof(draw));
    draw.room_id = 42u;
    draw.operation.client_operation_id = 7u;
    draw.operation.expected_canvas_revision = 3u;
    draw.operation.patch_count = 1u;
    draw.operation.patches[0] = (DgDrawPatch){2u, 3u, {'#', 4u}};
    assert(dg_protocol_encode_draw(encoded, sizeof(encoded), &length, &draw) == TG_OK);
    DgDrawRequest decoded_draw;
    assert(dg_protocol_decode_draw(&decoded_draw, encoded, length) == TG_OK);
    assert(decoded_draw.room_id == 42u);
    assert(decoded_draw.operation.patches[0].cell.glyph == '#');
}

static void test_snapshot_and_delta(void)
{
    DgRoomSnapshot snapshot;
    memset(&snapshot, 0, sizeof(snapshot));
    snapshot.room_id = 8u;
    strcpy(snapshot.room_name, "snapshot room");
    snapshot.phase = DG_ROOM_DRAWING;
    snapshot.room_seq = 12u;
    snapshot.self_participant_id = 2u;
    snapshot.owner_participant_id = 2u;
    snapshot.drawer_participant_id = 2u;
    snapshot.participant_count = 1u;
    snapshot.participants[0].participant_id = 2u;
    snapshot.participants[0].account_id = 3u;
    strcpy(snapshot.participants[0].display_name, "player");
    snapshot.participants[0].ready = true;
    snapshot.participants[0].connected = true;
    assert(dg_canvas_init(&snapshot.canvas, 5u, 3u) == TG_OK);
    assert(dg_canvas_set(&snapshot.canvas, 1u, 1u, (DgCanvasCell){'#', 2u}) == TG_OK);

    uint8_t encoded[4096];
    size_t length = 0u;
    assert(dg_protocol_encode_room_snapshot(encoded, sizeof(encoded), &length, &snapshot) == TG_OK);
    DgRoomSnapshot decoded;
    memset(&decoded, 0, sizeof(decoded));
    assert(dg_protocol_decode_room_snapshot(&decoded, encoded, length) == TG_OK);
    assert(decoded.room_seq == snapshot.room_seq);
    assert(decoded.self_participant_id == snapshot.self_participant_id);
    assert(decoded.canvas.revision == snapshot.canvas.revision);
    assert(dg_canvas_cell(&decoded.canvas, 1u, 1u)->glyph == '#');
    dg_room_snapshot_destroy(&decoded);
    dg_room_snapshot_destroy(&snapshot);

    DgRoomDelta delta;
    memset(&delta, 0, sizeof(delta));
    delta.room_id = 8u;
    delta.room_seq = 13u;
    delta.phase = DG_ROOM_DRAWING;
    delta.canvas_revision = 2u;
    delta.participant_id = 2u;
    delta.has_connection_change = true;
    delta.participant_connected = false;
    strcpy(delta.description, "player disconnected");
    assert(dg_protocol_encode_room_delta(encoded, sizeof(encoded), &length, &delta) == TG_OK);
    DgRoomDelta decoded_delta;
    assert(dg_protocol_decode_room_delta(&decoded_delta, encoded, length) == TG_OK);
    assert(decoded_delta.has_connection_change);
    assert(!decoded_delta.participant_connected);
}

int main(void)
{
    test_frame();
    test_requests();
    test_snapshot_and_delta();
    return 0;
}
