#include <stdio.h>
#include <string.h>

#include <unity.h>

#include <draw_room/room.h>

void setUp(void) {}
void tearDown(void) {}

static DgRoomConfig dg_test_relay_config(void)
{
    DgRoomConfig config;
    memset(&config, 0, sizeof(config));
    config.min_players = 2u;
    config.max_players = 4u;
    config.is_public = true;
    snprintf(config.room_name, sizeof(config.room_name), "relay room");
    config.mode = DG_ROOM_MODE_RELAY;
    config.rule.is_monochrome = false;
    config.rule.max_drawing_submit_seconds = 60u;
    config.rule.max_prompt_submit_seconds = 30u;
    return config;
}

static DgRoomConfig dg_test_guess_config(void)
{
    DgRoomConfig config;
    memset(&config, 0, sizeof(config));
    config.min_players = 1u;
    config.max_players = 4u;
    config.mode = DG_ROOM_MODE_GUESS;
    config.canvas_width = 8u;
    config.canvas_height = 4u;
    snprintf(config.allowed_glyphs, sizeof(config.allowed_glyphs), " #.");
    snprintf(config.prompt, sizeof(config.prompt), "cat");
    return config;
}

static uint64_t dg_test_join(DgRoom *room, uint64_t account_id, const char *name)
{
    DgRoomEvent event;
    memset(&event, 0, sizeof(event));
    event.type = DG_ROOM_EVENT_PLAYER_JOIN;
    event.data.join.account_id = account_id;
    snprintf(event.data.join.display_name, sizeof(event.data.join.display_name), "%s", name);

    DgRoomEffectList effects;
    TEST_ASSERT_EQUAL(TG_OK, dg_room_apply_event(room, &event, &effects));
    TEST_ASSERT_EQUAL(1u, effects.count);
    TEST_ASSERT_EQUAL(DG_ROOM_EFFECT_BROADCAST, effects.items[0].type);
    return effects.items[0].participant_id;
}

static TgResult dg_test_start(DgRoom *room, uint64_t owner_id, DgRoomEffectList *effects)
{
    DgRoomEvent event;
    memset(&event, 0, sizeof(event));
    event.type = DG_ROOM_EVENT_START_REQUEST;
    event.participant_id = owner_id;
    return dg_room_apply_event(room, &event, effects);
}

static TgResult dg_test_submit_prompt(
    DgRoom *room,
    uint64_t participant_id,
    const char *text,
    DgRoomEffectList *effects
)
{
    DgRoomEvent event;
    memset(&event, 0, sizeof(event));
    event.type = DG_ROOM_EVENT_SUBMIT_PROMPT;
    event.participant_id = participant_id;
    snprintf(event.data.prompt_text, sizeof(event.data.prompt_text), "%s", text);
    return dg_room_apply_event(room, &event, effects);
}

static TgResult dg_test_submit_drawing(DgRoom *room, uint64_t participant_id, DgRoomEffectList *effects)
{
    DgRoomEvent event;
    memset(&event, 0, sizeof(event));
    event.type = DG_ROOM_EVENT_SUBMIT_DRAWING;
    event.participant_id = participant_id;
    event.data.draw.client_operation_id = 1u;
    event.data.draw.expected_canvas_revision = 0u;
    event.data.draw.patch_count = 1u;
    event.data.draw.patches[0] = (DgDrawPatch){0u, 0u, {'#', 1u}};
    return dg_room_apply_event(room, &event, effects);
}

static void test_relay_full_game_reaches_gallery(void)
{
    DgRoom room;
    DgRoomConfig config = dg_test_relay_config();
    TEST_ASSERT_EQUAL(TG_OK, dg_room_init(&room, 1u, &config));

    uint64_t p0 = dg_test_join(&room, 100u, "alice");
    uint64_t p1 = dg_test_join(&room, 101u, "bob");
    uint64_t p2 = dg_test_join(&room, 102u, "carol");

    DgRoomEffectList effects;
    TEST_ASSERT_EQUAL(TG_OK, dg_test_start(&room, p0, &effects));
    TEST_ASSERT_EQUAL(DG_ROOM_PROMPT_ROUND, room.phase);
    TEST_ASSERT_TRUE(room.has_session);
    TEST_ASSERT_EQUAL(3u, room.session.total_rounds);

    /* round 0: prompts */
    TEST_ASSERT_EQUAL(TG_OK, dg_test_submit_prompt(&room, p0, "a cat", &effects));
    TEST_ASSERT_EQUAL(DG_ROOM_PROMPT_ROUND, room.phase);
    TEST_ASSERT_EQUAL(TG_OK, dg_test_submit_prompt(&room, p1, "a dog", &effects));
    TEST_ASSERT_EQUAL(TG_OK, dg_test_submit_prompt(&room, p2, "a bird", &effects));
    TEST_ASSERT_EQUAL(DG_ROOM_DRAWING_ROUND, room.phase);
    TEST_ASSERT_EQUAL(1u, room.session.round);

    /* round 1: drawings */
    TEST_ASSERT_EQUAL(TG_OK, dg_test_submit_drawing(&room, p0, &effects));
    TEST_ASSERT_EQUAL(TG_OK, dg_test_submit_drawing(&room, p1, &effects));
    TEST_ASSERT_EQUAL(TG_OK, dg_test_submit_drawing(&room, p2, &effects));
    TEST_ASSERT_EQUAL(DG_ROOM_PROMPT_ROUND, room.phase);
    TEST_ASSERT_EQUAL(2u, room.session.round);

    /* round 2: prompts (final round for N=3 players) */
    TEST_ASSERT_EQUAL(TG_OK, dg_test_submit_prompt(&room, p0, "guess 1", &effects));
    TEST_ASSERT_EQUAL(TG_OK, dg_test_submit_prompt(&room, p1, "guess 2", &effects));
    TEST_ASSERT_EQUAL(TG_OK, dg_test_submit_prompt(&room, p2, "guess 3", &effects));
    TEST_ASSERT_EQUAL(DG_ROOM_GALLERY, room.phase);
    TEST_ASSERT_TRUE(room.session.finished);

    DgRoomSnapshot snapshot;
    TEST_ASSERT_EQUAL(TG_OK, dg_room_build_snapshot(&room, &snapshot));
    TEST_ASSERT_EQUAL(DG_ROOM_GALLERY, snapshot.phase);
    TEST_ASSERT_EQUAL(3u, snapshot.thread_count);
    for (uint8_t t = 0u; t < snapshot.thread_count; ++t) {
        TEST_ASSERT_EQUAL(3u, snapshot.threads[t].submission_count);
    }
    dg_room_snapshot_destroy(&snapshot);

    dg_room_destroy(&room);
}

static void test_guess_mode_happy_path(void)
{
    DgRoom room;
    DgRoomConfig config = dg_test_guess_config();
    TEST_ASSERT_EQUAL(TG_OK, dg_room_init(&room, 2u, &config));

    uint64_t owner = dg_test_join(&room, 200u, "owner");
    uint64_t guesser = dg_test_join(&room, 201u, "guesser");

    DgRoomEffectList effects;
    TEST_ASSERT_EQUAL(TG_OK, dg_test_start(&room, owner, &effects));
    TEST_ASSERT_EQUAL(DG_ROOM_GUESS_DRAWING, room.phase);
    TEST_ASSERT_EQUAL(owner, room.drawer_participant_id);

    DgRoomEvent draw_event;
    memset(&draw_event, 0, sizeof(draw_event));
    draw_event.type = DG_ROOM_EVENT_DRAW_OPERATION;
    draw_event.participant_id = owner;
    draw_event.data.draw.client_operation_id = 1u;
    draw_event.data.draw.expected_canvas_revision = room.canvas.revision;
    draw_event.data.draw.patch_count = 1u;
    draw_event.data.draw.patches[0] = (DgDrawPatch){0u, 0u, {'#', 1u}};
    TEST_ASSERT_EQUAL(TG_OK, dg_room_apply_event(&room, &draw_event, &effects));
    TEST_ASSERT_TRUE(effects.items[0].has_draw);

    DgRoomEvent guess_event;
    memset(&guess_event, 0, sizeof(guess_event));
    guess_event.type = DG_ROOM_EVENT_GUESS_SUBMITTED;
    guess_event.participant_id = guesser;
    snprintf(guess_event.data.guess, sizeof(guess_event.data.guess), "cat");
    TEST_ASSERT_EQUAL(TG_OK, dg_room_apply_event(&room, &guess_event, &effects));
    TEST_ASSERT_EQUAL(DG_ROOM_GUESS_ROUND_RESULT, room.phase);

    dg_room_destroy(&room);
}

static void test_leave_mid_round_relay_records_blank(void)
{
    DgRoom room;
    DgRoomConfig config = dg_test_relay_config();
    TEST_ASSERT_EQUAL(TG_OK, dg_room_init(&room, 3u, &config));

    uint64_t p0 = dg_test_join(&room, 300u, "a");
    uint64_t p1 = dg_test_join(&room, 301u, "b");
    uint64_t p2 = dg_test_join(&room, 302u, "c");

    DgRoomEffectList effects;
    TEST_ASSERT_EQUAL(TG_OK, dg_test_start(&room, p0, &effects));

    TEST_ASSERT_EQUAL(TG_OK, dg_test_submit_prompt(&room, p0, "one", &effects));
    TEST_ASSERT_EQUAL(TG_OK, dg_test_submit_prompt(&room, p1, "two", &effects));
    /* p2 leaves before submitting round 0's prompt */

    DgRoomEvent leave_event;
    memset(&leave_event, 0, sizeof(leave_event));
    leave_event.type = DG_ROOM_EVENT_LEAVE;
    leave_event.participant_id = p2;
    TEST_ASSERT_EQUAL(TG_OK, dg_room_apply_event(&room, &leave_event, &effects));

    TEST_ASSERT_EQUAL(2u, room.participant_count);
    TEST_ASSERT_EQUAL(DG_ROOM_DRAWING_ROUND, room.phase);
    TEST_ASSERT_EQUAL(1u, room.session.round);

    /* p2's own thread (index 2: round 0 maps participant index i to thread i) got a blank prompt */
    TEST_ASSERT_EQUAL(1u, room.session.threads[2].submission_count);
    TEST_ASSERT_TRUE(room.session.threads[2].submissions[0].is_blank);
    TEST_ASSERT_EQUAL(DG_SUBMISSION_PROMPT, room.session.threads[2].submissions[0].type);

    dg_room_destroy(&room);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_relay_full_game_reaches_gallery);
    RUN_TEST(test_guess_mode_happy_path);
    RUN_TEST(test_leave_mid_round_relay_records_blank);
    return UNITY_END();
}
