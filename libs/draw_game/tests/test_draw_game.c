#include <string.h>

#include <unity.h>

#include <draw_game/game.h>

void setUp(void) {}
void tearDown(void) {}

static const uint64_t PARTICIPANTS[4] = {10u, 20u, 30u, 40u};

static TgResult dg_test_init_session(DgGameSession *session, size_t participant_count)
{
    DgGameRule rule = {false, 60u, 30u};
    return dg_game_session_init(session, &rule, PARTICIPANTS, participant_count, 8u, 4u);
}

static DgSubmission dg_test_prompt(uint64_t owner, const char *text)
{
    DgSubmission submission;
    memset(&submission, 0, sizeof(submission));
    submission.type = DG_SUBMISSION_PROMPT;
    submission.owner_participant_id = owner;
    snprintf(submission.prompt_text, sizeof(submission.prompt_text), "%s", text);
    return submission;
}

static DgSubmission dg_test_drawing(uint64_t owner, uint16_t width, uint16_t height)
{
    DgSubmission submission;
    memset(&submission, 0, sizeof(submission));
    submission.type = DG_SUBMISSION_DRAWING;
    submission.owner_participant_id = owner;
    TEST_ASSERT_EQUAL(TG_OK, dg_canvas_init(&submission.drawing, width, height));
    return submission;
}

static void test_round_zero_is_prompt_and_own_thread(void)
{
    DgGameSession session;
    TEST_ASSERT_EQUAL(TG_OK, dg_test_init_session(&session, 4u));

    TEST_ASSERT_EQUAL(DG_SUBMISSION_PROMPT, dg_game_session_submission_type_this_round(&session));

    for (size_t i = 0u; i < 4u; ++i) {
        DgThread *thread = dg_game_session_thread_this_round(&session, PARTICIPANTS[i]);
        TEST_ASSERT_EQUAL_PTR(&session.threads[i], thread);
    }

    dg_game_session_destroy(&session);
}

static void test_rotation_formula_across_rounds(void)
{
    DgGameSession session;
    TEST_ASSERT_EQUAL(TG_OK, dg_test_init_session(&session, 4u));

    /* round r, participant index i -> thread (i + r) mod N */
    session.round = 1u;
    TEST_ASSERT_EQUAL_PTR(&session.threads[1], dg_game_session_thread_this_round(&session, PARTICIPANTS[0]));
    TEST_ASSERT_EQUAL_PTR(&session.threads[2], dg_game_session_thread_this_round(&session, PARTICIPANTS[1]));
    TEST_ASSERT_EQUAL_PTR(&session.threads[0], dg_game_session_thread_this_round(&session, PARTICIPANTS[3]));

    session.round = 3u;
    TEST_ASSERT_EQUAL_PTR(&session.threads[3], dg_game_session_thread_this_round(&session, PARTICIPANTS[0]));
    TEST_ASSERT_EQUAL_PTR(&session.threads[2], dg_game_session_thread_this_round(&session, PARTICIPANTS[3]));

    dg_game_session_destroy(&session);
}

static void test_submission_type_alternates_by_round_parity(void)
{
    DgGameSession session;
    TEST_ASSERT_EQUAL(TG_OK, dg_test_init_session(&session, 3u));

    session.round = 0u;
    TEST_ASSERT_EQUAL(DG_SUBMISSION_PROMPT, dg_game_session_submission_type_this_round(&session));
    session.round = 1u;
    TEST_ASSERT_EQUAL(DG_SUBMISSION_DRAWING, dg_game_session_submission_type_this_round(&session));
    session.round = 2u;
    TEST_ASSERT_EQUAL(DG_SUBMISSION_PROMPT, dg_game_session_submission_type_this_round(&session));

    dg_game_session_destroy(&session);
}

static void test_thread_append_and_last_submission(void)
{
    DgThread thread;
    memset(&thread, 0, sizeof(thread));
    TEST_ASSERT_NULL(dg_thread_last_submission(&thread));

    DgSubmission prompt = dg_test_prompt(1u, "a cat");
    TEST_ASSERT_EQUAL(TG_OK, dg_thread_append_submission(&thread, &prompt));
    TEST_ASSERT_EQUAL(1u, thread.submission_count);
    const DgSubmission *last = dg_thread_last_submission(&thread);
    TEST_ASSERT_NOT_NULL(last);
    TEST_ASSERT_EQUAL_STRING("a cat", last->prompt_text);

    DgSubmission drawing = dg_test_drawing(2u, 4u, 4u);
    TEST_ASSERT_EQUAL(TG_OK, dg_thread_append_submission(&thread, &drawing));
    dg_canvas_destroy(&drawing.drawing);
    TEST_ASSERT_EQUAL(2u, thread.submission_count);
    last = dg_thread_last_submission(&thread);
    TEST_ASSERT_EQUAL(DG_SUBMISSION_DRAWING, last->type);
    TEST_ASSERT_NOT_NULL(last->drawing.cells);

    for (size_t i = 0u; i < thread.submission_count; ++i) {
        if (thread.submissions[i].type == DG_SUBMISSION_DRAWING) {
            dg_canvas_destroy(&thread.submissions[i].drawing);
        }
    }
}

static void test_round_advance_and_finish(void)
{
    DgGameSession session;
    TEST_ASSERT_EQUAL(TG_OK, dg_test_init_session(&session, 2u));

    TEST_ASSERT_FALSE(dg_game_session_round_complete(&session));
    /* advancing before everyone submits is rejected */
    TEST_ASSERT_EQUAL(TG_ERR_INVALID, dg_game_session_advance_round(&session));

    DgSubmission p0 = dg_test_prompt(PARTICIPANTS[0], "one");
    DgSubmission p1 = dg_test_prompt(PARTICIPANTS[1], "two");
    TEST_ASSERT_EQUAL(TG_OK, dg_game_session_record_submission(&session, PARTICIPANTS[0], &p0));
    TEST_ASSERT_FALSE(dg_game_session_round_complete(&session));
    TEST_ASSERT_EQUAL(TG_OK, dg_game_session_record_submission(&session, PARTICIPANTS[1], &p1));
    TEST_ASSERT_TRUE(dg_game_session_round_complete(&session));

    /* double submission in the same round is rejected */
    TEST_ASSERT_EQUAL(TG_ERR_INVALID, dg_game_session_record_submission(&session, PARTICIPANTS[0], &p0));

    TEST_ASSERT_EQUAL(TG_OK, dg_game_session_advance_round(&session));
    TEST_ASSERT_EQUAL(1u, session.round);
    TEST_ASSERT_FALSE(session.finished);

    DgSubmission d0 = dg_test_drawing(PARTICIPANTS[0], 8u, 4u);
    DgSubmission d1 = dg_test_drawing(PARTICIPANTS[1], 8u, 4u);
    TEST_ASSERT_EQUAL(TG_OK, dg_game_session_record_submission(&session, PARTICIPANTS[0], &d0));
    TEST_ASSERT_EQUAL(TG_OK, dg_game_session_record_submission(&session, PARTICIPANTS[1], &d1));
    dg_canvas_destroy(&d0.drawing);
    dg_canvas_destroy(&d1.drawing);

    TEST_ASSERT_EQUAL(TG_OK, dg_game_session_advance_round(&session));
    TEST_ASSERT_TRUE(session.finished);

    dg_game_session_destroy(&session);
}

static void test_gallery_available_only_when_finished_and_marks_missing(void)
{
    DgGameSession session;
    TEST_ASSERT_EQUAL(TG_OK, dg_test_init_session(&session, 2u));

    const DgThread *threads = NULL;
    size_t count = 0u;
    TEST_ASSERT_EQUAL(TG_ERR_INVALID, dg_game_session_gallery(&session, &threads, &count));

    /* participant 1 goes silent: round 0 gets a blank prompt (mirrors Disconnection Handling) */
    DgSubmission p0 = dg_test_prompt(PARTICIPANTS[0], "one");
    DgSubmission blank_prompt = dg_test_prompt(PARTICIPANTS[1], "");
    blank_prompt.is_blank = true;
    TEST_ASSERT_EQUAL(TG_OK, dg_game_session_record_submission(&session, PARTICIPANTS[0], &p0));
    TEST_ASSERT_EQUAL(TG_OK, dg_game_session_record_submission(&session, PARTICIPANTS[1], &blank_prompt));
    TEST_ASSERT_EQUAL(TG_OK, dg_game_session_advance_round(&session));

    DgSubmission d0 = dg_test_drawing(PARTICIPANTS[0], 8u, 4u);
    DgSubmission blank_drawing = dg_test_drawing(PARTICIPANTS[1], 8u, 4u);
    blank_drawing.is_blank = true;
    TEST_ASSERT_EQUAL(TG_OK, dg_game_session_record_submission(&session, PARTICIPANTS[0], &d0));
    TEST_ASSERT_EQUAL(TG_OK, dg_game_session_record_submission(&session, PARTICIPANTS[1], &blank_drawing));
    dg_canvas_destroy(&d0.drawing);
    dg_canvas_destroy(&blank_drawing.drawing);
    TEST_ASSERT_EQUAL(TG_OK, dg_game_session_advance_round(&session));
    TEST_ASSERT_TRUE(session.finished);

    TEST_ASSERT_EQUAL(TG_OK, dg_game_session_gallery(&session, &threads, &count));
    TEST_ASSERT_EQUAL(2u, count);
    /* rotation moves participant 1 to a different thread each round: their
     * round-0 blank prompt lands on thread[1] (their own thread), their
     * round-1 blank drawing lands on thread[0] (participant 0's thread) */
    TEST_ASSERT_EQUAL(2u, threads[0].submission_count);
    TEST_ASSERT_FALSE(threads[0].submissions[0].is_blank);
    TEST_ASSERT_TRUE(threads[0].submissions[1].is_blank);
    TEST_ASSERT_EQUAL(2u, threads[1].submission_count);
    TEST_ASSERT_TRUE(threads[1].submissions[0].is_blank);
    TEST_ASSERT_FALSE(threads[1].submissions[1].is_blank);

    dg_game_session_destroy(&session);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_round_zero_is_prompt_and_own_thread);
    RUN_TEST(test_rotation_formula_across_rounds);
    RUN_TEST(test_submission_type_alternates_by_round_parity);
    RUN_TEST(test_thread_append_and_last_submission);
    RUN_TEST(test_round_advance_and_finish);
    RUN_TEST(test_gallery_available_only_when_finished_and_marks_missing);
    return UNITY_END();
}
