#include <draw_game/game.h>

#include <stdio.h>
#include <string.h>

static void dg_copy_string(char *destination, size_t capacity, const char *source)
{
    if (capacity == 0u) {
        return;
    }
    snprintf(destination, capacity, "%s", source != NULL ? source : "");
}

static size_t dg_game_session_participant_index(const DgGameSession *session, uint64_t participant_id)
{
    for (size_t i = 0u; i < session->participant_count; ++i) {
        if (session->participant_ids[i] == participant_id) {
            return i;
        }
    }
    return SIZE_MAX;
}

TgResult dg_game_session_init(
    DgGameSession *session,
    const DgGameRule *rule,
    const uint64_t *participant_ids,
    size_t participant_count,
    uint16_t canvas_width,
    uint16_t canvas_height
)
{
    if (session == NULL || rule == NULL || participant_ids == NULL ||
        participant_count == 0u || participant_count > DG_GAME_PLAYER_MAX ||
        canvas_width == 0u || canvas_height == 0u) {
        return TG_ERR_INVALID;
    }

    memset(session, 0, sizeof(*session));
    session->rule = *rule;
    session->canvas_width = canvas_width;
    session->canvas_height = canvas_height;
    session->round = 0u;
    session->total_rounds = (uint32_t)participant_count;
    session->thread_count = participant_count;
    session->participant_count = participant_count;
    for (size_t i = 0u; i < participant_count; ++i) {
        session->participant_ids[i] = participant_ids[i];
    }
    return TG_OK;
}

void dg_game_session_destroy(DgGameSession *session)
{
    if (session == NULL) {
        return;
    }
    for (size_t t = 0u; t < session->thread_count; ++t) {
        DgThread *thread = &session->threads[t];
        for (size_t s = 0u; s < thread->submission_count; ++s) {
            if (thread->submissions[s].type == DG_SUBMISSION_DRAWING) {
                dg_canvas_destroy(&thread->submissions[s].drawing);
            }
        }
    }
    memset(session, 0, sizeof(*session));
}

DgSubmissionType dg_game_session_submission_type_this_round(const DgGameSession *session)
{
    return (session->round % 2u == 0u) ? DG_SUBMISSION_PROMPT : DG_SUBMISSION_DRAWING;
}

DgThread *dg_game_session_thread_this_round(DgGameSession *session, uint64_t participant_id)
{
    if (session == NULL || session->thread_count == 0u) {
        return NULL;
    }
    size_t index = dg_game_session_participant_index(session, participant_id);
    if (index == SIZE_MAX) {
        return NULL;
    }
    size_t thread_index = (index + session->round) % session->thread_count;
    return &session->threads[thread_index];
}

TgResult dg_thread_append_submission(DgThread *thread, const DgSubmission *submission)
{
    if (thread == NULL || submission == NULL) {
        return TG_ERR_INVALID;
    }
    if (thread->submission_count >= DG_GAME_SUBMISSION_MAX) {
        return TG_ERR_NOMEM;
    }
    if (submission->type == DG_SUBMISSION_DRAWING && submission->drawing.cells == NULL) {
        return TG_ERR_INVALID;
    }

    DgSubmission *slot = &thread->submissions[thread->submission_count];
    memset(slot, 0, sizeof(*slot));
    slot->type = submission->type;
    slot->owner_participant_id = submission->owner_participant_id;
    slot->is_blank = submission->is_blank;

    if (submission->type == DG_SUBMISSION_PROMPT) {
        dg_copy_string(slot->prompt_text, sizeof(slot->prompt_text), submission->prompt_text);
    } else {
        TgResult result = dg_canvas_clone(&slot->drawing, &submission->drawing);
        if (result != TG_OK) {
            return result;
        }
    }

    ++thread->submission_count;
    return TG_OK;
}

const DgSubmission *dg_thread_last_submission(const DgThread *thread)
{
    if (thread == NULL || thread->submission_count == 0u) {
        return NULL;
    }
    return &thread->submissions[thread->submission_count - 1u];
}

TgResult dg_game_session_record_submission(
    DgGameSession *session,
    uint64_t participant_id,
    const DgSubmission *submission
)
{
    if (session == NULL || submission == NULL) {
        return TG_ERR_INVALID;
    }
    size_t index = dg_game_session_participant_index(session, participant_id);
    if (index == SIZE_MAX) {
        return TG_ERR_NOT_FOUND;
    }
    if (session->round_submitted[index]) {
        return TG_ERR_INVALID;
    }
    if (submission->type != dg_game_session_submission_type_this_round(session)) {
        return TG_ERR_INVALID;
    }

    DgThread *thread = dg_game_session_thread_this_round(session, participant_id);
    TgResult result = dg_thread_append_submission(thread, submission);
    if (result != TG_OK) {
        return result;
    }

    session->round_submitted[index] = true;
    return TG_OK;
}

bool dg_game_session_round_complete(const DgGameSession *session)
{
    if (session == NULL) {
        return false;
    }
    for (size_t i = 0u; i < session->participant_count; ++i) {
        if (!session->round_submitted[i]) {
            return false;
        }
    }
    return true;
}

bool dg_game_session_has_submitted_this_round(const DgGameSession *session, uint64_t participant_id)
{
    if (session == NULL) {
        return true;
    }
    size_t index = dg_game_session_participant_index(session, participant_id);
    if (index == SIZE_MAX) {
        return true;
    }
    return session->round_submitted[index];
}

TgResult dg_game_session_advance_round(DgGameSession *session)
{
    if (session == NULL) {
        return TG_ERR_INVALID;
    }
    if (!dg_game_session_round_complete(session)) {
        return TG_ERR_INVALID;
    }

    ++session->round;
    memset(session->round_submitted, 0, sizeof(session->round_submitted));
    if (session->round >= session->total_rounds) {
        session->finished = true;
    }
    return TG_OK;
}

TgResult dg_game_session_gallery(
    const DgGameSession *session,
    const DgThread **out_threads,
    size_t *out_count
)
{
    if (session == NULL || out_threads == NULL || out_count == NULL) {
        return TG_ERR_INVALID;
    }
    if (!session->finished) {
        return TG_ERR_INVALID;
    }
    *out_threads = session->threads;
    *out_count = session->thread_count;
    return TG_OK;
}
