#ifndef DRAW_GAME_GAME_H
#define DRAW_GAME_GAME_H

#include <draw_canvas/canvas.h>

#define DG_GAME_PLAYER_MAX 16u
#define DG_GAME_THREAD_MAX DG_GAME_PLAYER_MAX
#define DG_GAME_SUBMISSION_MAX DG_GAME_PLAYER_MAX
#define DG_GAME_PROMPT_TEXT_MAX 128u

typedef enum DgSubmissionType {
    DG_SUBMISSION_PROMPT = 0,
    DG_SUBMISSION_DRAWING
} DgSubmissionType;

typedef struct DgSubmission {
    DgSubmissionType type;
    uint64_t owner_participant_id;
    bool is_blank;
    char prompt_text[DG_GAME_PROMPT_TEXT_MAX];
    DgCanvas drawing;
} DgSubmission;

typedef struct DgThread {
    DgSubmission submissions[DG_GAME_SUBMISSION_MAX];
    size_t submission_count;
} DgThread;

typedef struct DgGameRule {
    bool is_monochrome;
    uint32_t max_drawing_submit_seconds;
    uint32_t max_prompt_submit_seconds;
} DgGameRule;

typedef struct DgGameSession {
    DgGameRule rule;
    uint16_t canvas_width;
    uint16_t canvas_height;
    uint32_t round;
    uint32_t total_rounds;
    DgThread threads[DG_GAME_THREAD_MAX];
    size_t thread_count;
    uint64_t participant_ids[DG_GAME_PLAYER_MAX];
    size_t participant_count;
    bool round_submitted[DG_GAME_PLAYER_MAX];
    bool finished;
} DgGameSession;

TgResult dg_game_session_init(
    DgGameSession *session,
    const DgGameRule *rule,
    const uint64_t *participant_ids,
    size_t participant_count,
    uint16_t canvas_width,
    uint16_t canvas_height
);
void dg_game_session_destroy(DgGameSession *session);

DgSubmissionType dg_game_session_submission_type_this_round(const DgGameSession *session);
DgThread *dg_game_session_thread_this_round(DgGameSession *session, uint64_t participant_id);

TgResult dg_thread_append_submission(DgThread *thread, const DgSubmission *submission);
const DgSubmission *dg_thread_last_submission(const DgThread *thread);

TgResult dg_game_session_record_submission(
    DgGameSession *session,
    uint64_t participant_id,
    const DgSubmission *submission
);
bool dg_game_session_round_complete(const DgGameSession *session);
bool dg_game_session_has_submitted_this_round(const DgGameSession *session, uint64_t participant_id);
TgResult dg_game_session_advance_round(DgGameSession *session);

TgResult dg_game_session_gallery(
    const DgGameSession *session,
    const DgThread **out_threads,
    size_t *out_count
);

#endif
