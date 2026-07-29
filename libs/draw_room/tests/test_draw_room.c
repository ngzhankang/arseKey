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

static TgResult dg_test_kick(
    DgRoom *room,
    uint64_t kicker_id,
    uint64_t target_id,
    DgRoomEffectList *effects
)
{
    DgRoomEvent event;
    memset(&event, 0, sizeof(event));
    event.type = DG_ROOM_EVENT_KICK_PLAYER;
    event.participant_id = kicker_id;
    event.data.kick_target_id = target_id;
    return dg_room_apply_event(room, &event, effects);
}

static TgResult dg_test_configure(
    DgRoom *room,
    uint64_t owner_id,
    const DgRoomConfig *new_config,
    DgRoomEffectList *effects
)
{
    DgRoomEvent event;
    memset(&event, 0, sizeof(event));
    event.type = DG_ROOM_EVENT_CONFIGURE;
    event.participant_id = owner_id;
    event.data.new_config = *new_config;
    return dg_room_apply_event(room, &event, effects);
}

static TgResult dg_test_end_game(DgRoom *room, uint64_t owner_id, DgRoomEffectList *effects)
{
    DgRoomEvent event;
    memset(&event, 0, sizeof(event));
    event.type = DG_ROOM_EVENT_END_GAME;
    event.participant_id = owner_id;
    return dg_room_apply_event(room, &event, effects);
}

static TgResult dg_test_round_timeout(DgRoom *room, DgRoomEffectList *effects)
{
    DgRoomEvent event;
    memset(&event, 0, sizeof(event));
    event.type = DG_ROOM_EVENT_ROUND_TIMEOUT;
    return dg_room_apply_event(room, &event, effects);
}

static void test_configure_room_while_waiting(void)
{
    DgRoom room;
    DgRoomConfig config = dg_test_relay_config();
    TEST_ASSERT_EQUAL(TG_OK, dg_room_init(&room, 1u, &config));

    uint64_t owner = dg_test_join(&room, 400u, "owner");
    uint64_t other = dg_test_join(&room, 401u, "other");

    DgRoomEffectList effects;
    DgRoomConfig updated = config;
    snprintf(updated.room_name, sizeof(updated.room_name), "renamed room");
    updated.max_players = 6u;
    TEST_ASSERT_EQUAL(TG_OK, dg_test_configure(&room, owner, &updated, &effects));
    TEST_ASSERT_EQUAL_STRING("renamed room", room.config.room_name);
    TEST_ASSERT_EQUAL(6u, room.config.max_players);

    /* not the owner */
    TEST_ASSERT_EQUAL(TG_OK, dg_test_configure(&room, other, &updated, &effects));
    TEST_ASSERT_EQUAL(DG_ROOM_EFFECT_REJECT, effects.items[0].type);

    /* cannot drop capacity below current participant count (2), even though
     * min_players <= max_players still holds */
    DgRoomConfig too_small = updated;
    too_small.min_players = 1u;
    too_small.max_players = 1u;
    TEST_ASSERT_EQUAL(TG_OK, dg_test_configure(&room, owner, &too_small, &effects));
    TEST_ASSERT_EQUAL(DG_ROOM_EFFECT_REJECT, effects.items[0].type);

    /* cannot change mode */
    DgRoomConfig wrong_mode = updated;
    wrong_mode.mode = DG_ROOM_MODE_GUESS;
    TEST_ASSERT_EQUAL(TG_OK, dg_test_configure(&room, owner, &wrong_mode, &effects));
    TEST_ASSERT_EQUAL(DG_ROOM_EFFECT_REJECT, effects.items[0].type);

    /* cannot configure once the game has started */
    DgRoomEffectList start_effects;
    TEST_ASSERT_EQUAL(TG_OK, dg_test_start(&room, owner, &start_effects));
    TEST_ASSERT_EQUAL(TG_OK, dg_test_configure(&room, owner, &updated, &effects));
    TEST_ASSERT_EQUAL(DG_ROOM_EFFECT_REJECT, effects.items[0].type);

    dg_room_destroy(&room);
}

static void test_kick_player_mid_round_records_blank(void)
{
    DgRoom room;
    DgRoomConfig config = dg_test_relay_config();
    TEST_ASSERT_EQUAL(TG_OK, dg_room_init(&room, 2u, &config));

    uint64_t p0 = dg_test_join(&room, 500u, "a");
    uint64_t p1 = dg_test_join(&room, 501u, "b");
    uint64_t p2 = dg_test_join(&room, 502u, "c");

    DgRoomEffectList effects;
    TEST_ASSERT_EQUAL(TG_OK, dg_test_start(&room, p0, &effects));
    TEST_ASSERT_EQUAL(TG_OK, dg_test_submit_prompt(&room, p0, "one", &effects));

    /* not the owner */
    TEST_ASSERT_EQUAL(TG_OK, dg_test_kick(&room, p1, p2, &effects));
    TEST_ASSERT_EQUAL(DG_ROOM_EFFECT_REJECT, effects.items[0].type);

    /* owner cannot kick themselves */
    TEST_ASSERT_EQUAL(TG_OK, dg_test_kick(&room, p0, p0, &effects));
    TEST_ASSERT_EQUAL(DG_ROOM_EFFECT_REJECT, effects.items[0].type);

    TEST_ASSERT_EQUAL(TG_OK, dg_test_kick(&room, p0, p2, &effects));
    TEST_ASSERT_EQUAL(DG_ROOM_EFFECT_BROADCAST, effects.items[0].type);
    TEST_ASSERT_TRUE(effects.items[0].removed_player);
    TEST_ASSERT_EQUAL(p2, effects.items[0].participant_id);
    TEST_ASSERT_EQUAL(2u, room.participant_count);

    /* p2's own thread (round 0, index 2) got a blank prompt from the kick's disconnection handling */
    TEST_ASSERT_EQUAL(1u, room.session.threads[2].submission_count);
    TEST_ASSERT_TRUE(room.session.threads[2].submissions[0].is_blank);

    /* kicking someone no longer in the room is rejected */
    TEST_ASSERT_EQUAL(TG_OK, dg_test_kick(&room, p0, p2, &effects));
    TEST_ASSERT_EQUAL(DG_ROOM_EFFECT_REJECT, effects.items[0].type);

    dg_room_destroy(&room);
}

static void test_end_game_returns_relay_room_to_waiting(void)
{
    DgRoom room;
    DgRoomConfig config = dg_test_relay_config();
    TEST_ASSERT_EQUAL(TG_OK, dg_room_init(&room, 3u, &config));

    uint64_t p0 = dg_test_join(&room, 600u, "a");
    uint64_t p1 = dg_test_join(&room, 601u, "b");

    DgRoomEffectList effects;

    /* cannot end a game that has not started */
    TEST_ASSERT_EQUAL(TG_OK, dg_test_end_game(&room, p0, &effects));
    TEST_ASSERT_EQUAL(DG_ROOM_EFFECT_REJECT, effects.items[0].type);

    TEST_ASSERT_EQUAL(TG_OK, dg_test_start(&room, p0, &effects));
    TEST_ASSERT_EQUAL(TG_OK, dg_test_submit_prompt(&room, p0, "one", &effects));

    /* not the owner */
    TEST_ASSERT_EQUAL(TG_OK, dg_test_end_game(&room, p1, &effects));
    TEST_ASSERT_EQUAL(DG_ROOM_EFFECT_REJECT, effects.items[0].type);

    TEST_ASSERT_EQUAL(TG_OK, dg_test_end_game(&room, p0, &effects));
    TEST_ASSERT_EQUAL(DG_ROOM_EFFECT_BROADCAST, effects.items[0].type);
    TEST_ASSERT_EQUAL(DG_ROOM_WAITING, room.phase);
    TEST_ASSERT_FALSE(room.has_session);
    TEST_ASSERT_EQUAL(2u, room.participant_count);

    dg_room_destroy(&room);
}

static void test_end_game_guess_mode_resets_drawer(void)
{
    DgRoom room;
    DgRoomConfig config = dg_test_guess_config();
    TEST_ASSERT_EQUAL(TG_OK, dg_room_init(&room, 4u, &config));

    uint64_t owner = dg_test_join(&room, 700u, "owner");
    DgRoomEffectList effects;
    TEST_ASSERT_EQUAL(TG_OK, dg_test_start(&room, owner, &effects));
    TEST_ASSERT_EQUAL(DG_ROOM_GUESS_DRAWING, room.phase);

    TEST_ASSERT_EQUAL(TG_OK, dg_test_end_game(&room, owner, &effects));
    TEST_ASSERT_EQUAL(DG_ROOM_WAITING, room.phase);
    TEST_ASSERT_EQUAL(0u, room.drawer_participant_id);

    dg_room_destroy(&room);
}

static void test_round_timeout_relay_auto_submits_blanks(void)
{
    DgRoom room;
    DgRoomConfig config = dg_test_relay_config();
    TEST_ASSERT_EQUAL(TG_OK, dg_room_init(&room, 5u, &config));

    uint64_t p0 = dg_test_join(&room, 800u, "a");
    /* p1 and p2's own threads (index 1, 2) are checked below by index, not by id */
    (void)dg_test_join(&room, 801u, "b");
    (void)dg_test_join(&room, 802u, "c");

    DgRoomEffectList effects;
    TEST_ASSERT_EQUAL(TG_OK, dg_test_start(&room, p0, &effects));
    TEST_ASSERT_EQUAL(TG_OK, dg_test_submit_prompt(&room, p0, "one", &effects));
    /* p1 and p2 never submit round 0's prompt */

    TEST_ASSERT_EQUAL(TG_OK, dg_test_round_timeout(&room, &effects));
    TEST_ASSERT_EQUAL(DG_ROOM_EFFECT_BROADCAST, effects.items[0].type);
    TEST_ASSERT_EQUAL(DG_ROOM_DRAWING_ROUND, room.phase);
    TEST_ASSERT_EQUAL(1u, room.session.round);

    /* p1's own thread (index 1) and p2's own thread (index 2) each got a blank prompt */
    TEST_ASSERT_EQUAL(1u, room.session.threads[1].submission_count);
    TEST_ASSERT_TRUE(room.session.threads[1].submissions[0].is_blank);
    TEST_ASSERT_EQUAL(1u, room.session.threads[2].submission_count);
    TEST_ASSERT_TRUE(room.session.threads[2].submissions[0].is_blank);
    /* p0 submitted for real */
    TEST_ASSERT_FALSE(room.session.threads[0].submissions[0].is_blank);

    /* no active timer once the room is idle */
    TEST_ASSERT_EQUAL(TG_OK, dg_test_end_game(&room, p0, &effects));
    TEST_ASSERT_EQUAL(TG_OK, dg_test_round_timeout(&room, &effects));
    TEST_ASSERT_EQUAL(DG_ROOM_EFFECT_REJECT, effects.items[0].type);

    dg_room_destroy(&room);
}

static void test_round_timeout_guess_mode(void)
{
    DgRoom room;
    DgRoomConfig config = dg_test_guess_config();
    TEST_ASSERT_EQUAL(TG_OK, dg_room_init(&room, 6u, &config));

    uint64_t owner = dg_test_join(&room, 900u, "owner");
    DgRoomEffectList effects;

    /* no active timer while waiting */
    TEST_ASSERT_EQUAL(TG_OK, dg_test_round_timeout(&room, &effects));
    TEST_ASSERT_EQUAL(DG_ROOM_EFFECT_REJECT, effects.items[0].type);

    TEST_ASSERT_EQUAL(TG_OK, dg_test_start(&room, owner, &effects));
    TEST_ASSERT_EQUAL(TG_OK, dg_test_round_timeout(&room, &effects));
    TEST_ASSERT_EQUAL(DG_ROOM_GUESS_ROUND_RESULT, room.phase);

    dg_room_destroy(&room);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_relay_full_game_reaches_gallery);
    RUN_TEST(test_guess_mode_happy_path);
    RUN_TEST(test_leave_mid_round_relay_records_blank);
    RUN_TEST(test_configure_room_while_waiting);
    RUN_TEST(test_kick_player_mid_round_records_blank);
    RUN_TEST(test_end_game_returns_relay_room_to_waiting);
    RUN_TEST(test_end_game_guess_mode_resets_drawer);
    RUN_TEST(test_round_timeout_relay_auto_submits_blanks);
    RUN_TEST(test_round_timeout_guess_mode);
    return UNITY_END();
}
