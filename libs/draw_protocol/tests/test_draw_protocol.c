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
    create.min_players = 2u;
    create.max_players = 8u;
    create.is_public = true;
    create.mode = DG_ROOM_MODE_RELAY;
    create.is_monochrome = false;
    create.max_drawing_submit_seconds = 60u;
    create.max_prompt_submit_seconds = 30u;
    create.canvas_width = 48u;
    create.canvas_height = 16u;
    strcpy(create.allowed_glyphs, " #.");
    strcpy(create.prompt, "cat");
    assert(dg_protocol_encode_create_room(encoded, sizeof(encoded), &length, &create) == TG_OK);
    DgCreateRoomRequest decoded_create;
    assert(dg_protocol_decode_create_room(&decoded_create, encoded, length) == TG_OK);
    assert(strcmp(decoded_create.room_name, create.room_name) == 0);
    assert(decoded_create.min_players == create.min_players);
    assert(decoded_create.max_players == create.max_players);
    assert(decoded_create.is_public == create.is_public);
    assert(decoded_create.mode == create.mode);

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

    DgSubmitPromptRequest prompt;
    memset(&prompt, 0, sizeof(prompt));
    prompt.room_id = 5u;
    strcpy(prompt.text, "a small cat");
    assert(dg_protocol_encode_submit_prompt(encoded, sizeof(encoded), &length, &prompt) == TG_OK);
    DgSubmitPromptRequest decoded_prompt;
    assert(dg_protocol_decode_submit_prompt(&decoded_prompt, encoded, length) == TG_OK);
    assert(decoded_prompt.room_id == 5u);
    assert(strcmp(decoded_prompt.text, prompt.text) == 0);

    DgSubmitDrawingRequest drawing;
    memset(&drawing, 0, sizeof(drawing));
    drawing.room_id = 6u;
    drawing.operation.client_operation_id = 1u;
    drawing.operation.patch_count = 1u;
    drawing.operation.patches[0] = (DgDrawPatch){0u, 0u, {'#', 1u}};
    assert(dg_protocol_encode_submit_drawing(encoded, sizeof(encoded), &length, &drawing) == TG_OK);
    DgSubmitDrawingRequest decoded_drawing;
    assert(dg_protocol_decode_submit_drawing(&decoded_drawing, encoded, length) == TG_OK);
    assert(decoded_drawing.room_id == 6u);
    assert(decoded_drawing.operation.patches[0].cell.glyph == '#');

    DgJoinRoomRequest join;
    memset(&join, 0, sizeof(join));
    strcpy(join.code, "AB12CD");
    assert(dg_protocol_encode_join_room(encoded, sizeof(encoded), &length, &join) == TG_OK);
    DgJoinRoomRequest decoded_join;
    assert(dg_protocol_decode_join_room(&decoded_join, encoded, length) == TG_OK);
    assert(strcmp(decoded_join.code, join.code) == 0);

    DgRoomListEntry entries[2];
    memset(entries, 0, sizeof(entries));
    strcpy(entries[0].code, "AAAAAA");
    strcpy(entries[0].room_name, "room one");
    entries[0].participant_count = 2u;
    entries[0].max_players = 4u;
    entries[0].mode = DG_ROOM_MODE_RELAY;
    strcpy(entries[1].code, "BBBBBB");
    strcpy(entries[1].room_name, "room two");
    entries[1].participant_count = 1u;
    entries[1].max_players = 8u;
    entries[1].mode = DG_ROOM_MODE_GUESS;
    assert(dg_protocol_encode_room_list(encoded, sizeof(encoded), &length, entries, 2u) == TG_OK);
    DgRoomListEntry decoded_entries[4];
    size_t decoded_count = 0u;
    assert(dg_protocol_decode_room_list(decoded_entries, 4u, &decoded_count, encoded, length) == TG_OK);
    assert(decoded_count == 2u);
    assert(strcmp(decoded_entries[0].code, "AAAAAA") == 0);
    assert(decoded_entries[0].mode == DG_ROOM_MODE_RELAY);
    assert(strcmp(decoded_entries[1].room_name, "room two") == 0);
    assert(decoded_entries[1].max_players == 8u);

    DgConfigureRoomRequest configure;
    memset(&configure, 0, sizeof(configure));
    configure.room_id = 7u;
    strcpy(configure.room_name, "renamed room");
    configure.min_players = 2u;
    configure.max_players = 6u;
    configure.is_public = true;
    assert(dg_protocol_encode_configure_room(encoded, sizeof(encoded), &length, &configure) == TG_OK);
    DgConfigureRoomRequest decoded_configure;
    assert(dg_protocol_decode_configure_room(&decoded_configure, encoded, length) == TG_OK);
    assert(decoded_configure.room_id == 7u);
    assert(strcmp(decoded_configure.room_name, "renamed room") == 0);
    assert(decoded_configure.max_players == 6u);
    assert(decoded_configure.is_public);

    DgKickPlayerRequest kick;
    memset(&kick, 0, sizeof(kick));
    kick.room_id = 9u;
    kick.target_participant_id = 3u;
    assert(dg_protocol_encode_kick_player(encoded, sizeof(encoded), &length, &kick) == TG_OK);
    DgKickPlayerRequest decoded_kick;
    assert(dg_protocol_decode_kick_player(&decoded_kick, encoded, length) == TG_OK);
    assert(decoded_kick.room_id == 9u);
    assert(decoded_kick.target_participant_id == 3u);
}

static void test_snapshot_and_delta(void)
{
    DgRoomSnapshot snapshot;
    memset(&snapshot, 0, sizeof(snapshot));
    snapshot.room_id = 8u;
    strcpy(snapshot.room_name, "snapshot room");
    strcpy(snapshot.code, "AB12CD");
    snapshot.mode = DG_ROOM_MODE_GUESS;
    snapshot.phase = DG_ROOM_GUESS_DRAWING;
    snapshot.room_seq = 12u;
    snapshot.round = 0u;
    snapshot.total_rounds = 0u;
    snapshot.self_participant_id = 2u;
    snapshot.owner_participant_id = 2u;
    snapshot.drawer_participant_id = 2u;
    snapshot.participant_count = 1u;
    snapshot.participants[0].participant_id = 2u;
    snapshot.participants[0].account_id = 3u;
    strcpy(snapshot.participants[0].display_name, "player");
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
    assert(decoded.mode == snapshot.mode);
    assert(strcmp(decoded.code, snapshot.code) == 0);
    assert(decoded.canvas.revision == snapshot.canvas.revision);
    assert(dg_canvas_cell(&decoded.canvas, 1u, 1u)->glyph == '#');
    dg_room_snapshot_destroy(&decoded);
    dg_room_snapshot_destroy(&snapshot);

    DgRoomDelta delta;
    memset(&delta, 0, sizeof(delta));
    delta.room_id = 8u;
    delta.room_seq = 13u;
    delta.phase = DG_ROOM_GUESS_DRAWING;
    delta.round = 0u;
    delta.canvas_revision = 2u;
    delta.participant_id = 2u;
    delta.has_connection_change = true;
    delta.participant_connected = false;
    delta.participant_removed = true;
    strcpy(delta.description, "player disconnected");
    assert(dg_protocol_encode_room_delta(encoded, sizeof(encoded), &length, &delta) == TG_OK);
    DgRoomDelta decoded_delta;
    assert(dg_protocol_decode_room_delta(&decoded_delta, encoded, length) == TG_OK);
    assert(decoded_delta.has_connection_change);
    assert(!decoded_delta.participant_connected);
    assert(decoded_delta.participant_removed);
}

static void test_gallery_snapshot(void)
{
    DgRoomSnapshot snapshot;
    memset(&snapshot, 0, sizeof(snapshot));
    snapshot.room_id = 9u;
    strcpy(snapshot.room_name, "gallery room");
    snapshot.mode = DG_ROOM_MODE_RELAY;
    snapshot.phase = DG_ROOM_GALLERY;
    snapshot.round = 2u;
    snapshot.total_rounds = 2u;
    snapshot.thread_count = 1u;

    DgThreadView *thread = &snapshot.threads[0];
    thread->submission_count = 2u;
    thread->submissions[0].type = DG_WIRE_SUBMISSION_PROMPT;
    thread->submissions[0].owner_participant_id = 1u;
    strcpy(thread->submissions[0].prompt_text, "a small cat");

    thread->submissions[1].type = DG_WIRE_SUBMISSION_DRAWING;
    thread->submissions[1].owner_participant_id = 2u;
    thread->submissions[1].is_blank = false;
    assert(dg_canvas_init(&thread->submissions[1].drawing, 4u, 2u) == TG_OK);
    assert(dg_canvas_set(&thread->submissions[1].drawing, 0u, 0u, (DgCanvasCell){'#', 1u}) == TG_OK);

    uint8_t encoded[4096];
    size_t length = 0u;
    assert(dg_protocol_encode_room_snapshot(encoded, sizeof(encoded), &length, &snapshot) == TG_OK);
    DgRoomSnapshot decoded;
    memset(&decoded, 0, sizeof(decoded));
    assert(dg_protocol_decode_room_snapshot(&decoded, encoded, length) == TG_OK);
    assert(decoded.phase == DG_ROOM_GALLERY);
    assert(decoded.thread_count == 1u);
    assert(decoded.threads[0].submission_count == 2u);
    assert(decoded.threads[0].submissions[0].type == DG_WIRE_SUBMISSION_PROMPT);
    assert(strcmp(decoded.threads[0].submissions[0].prompt_text, "a small cat") == 0);
    assert(decoded.threads[0].submissions[1].type == DG_WIRE_SUBMISSION_DRAWING);
    assert(dg_canvas_cell(&decoded.threads[0].submissions[1].drawing, 0u, 0u)->glyph == '#');

    dg_room_snapshot_destroy(&decoded);
    dg_room_snapshot_destroy(&snapshot);
}

int main(void)
{
    test_frame();
    test_requests();
    test_snapshot_and_delta();
    test_gallery_snapshot();
    return 0;
}
