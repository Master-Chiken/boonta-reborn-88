#ifndef BOONTA_REBORN_GAMEPLAY_STATE_H
#define BOONTA_REBORN_GAMEPLAY_STATE_H

#include <math.h>
#include <stddef.h>
#include "route_cursor.h"

#define BOONTA_RIVAL_COUNT 3U
#define BOONTA_RACE_LAP_CAPACITY 3U
#define BOONTA_RACE_PARTICIPANT_COUNT (BOONTA_RIVAL_COUNT + 1U)
#define BOONTA_MAX_FRAME_SCALE 3.0f
#define BOONTA_MAX_LATERAL_VELOCITY 0.085f

typedef enum {
    BOONTA_RACE_SESSION_READY = 0,
    BOONTA_RACE_SESSION_ACTIVE = 1,
    BOONTA_RACE_SESSION_PAUSED = 2,
    BOONTA_RACE_SESSION_RESULTS = 3
} BoontaRaceSessionPhase;

/*
 * Resettable live race state. Kept separate from renderer/camera bookkeeping so
 * the exact Y-button restart transition can be exercised by host tests.
 */
typedef struct {
    /* Physical route distance drives geometry and movement; route_progress drives race ranking. */
    float distance;
    float route_progress;
    unsigned int lap_count;
    float race_seconds;
    float lap_seconds;
    float last_lap_seconds;
    float best_lap_seconds;
    float lap_times[BOONTA_RACE_LAP_CAPACITY];
    unsigned int lap_times_recorded_mask;
    float player_finish_seconds;
    float player_finish_progress;
    unsigned int finish_position;
    float speed;
    float pitch_down;
    float player_lateral;
    float lateral_velocity;
    float boost;
    float engine_heat;
    int boost_overheated;
    int boost_active;
    int slide_active;
    float rival_z[BOONTA_RIVAL_COUNT];
    float rival_progress[BOONTA_RIVAL_COUNT];
    float rival_start_progress[BOONTA_RIVAL_COUNT];
    float rival_finish_seconds[BOONTA_RIVAL_COUNT];
    float rival_finish_progress[BOONTA_RIVAL_COUNT];
    unsigned int rival_finished_mask;
    float rival_lateral[BOONTA_RIVAL_COUNT];
    float rival_speed[BOONTA_RIVAL_COUNT];
    unsigned int rival_rivalry[BOONTA_RIVAL_COUNT];
    unsigned int rival_overtakes[BOONTA_RIVAL_COUNT];
    unsigned int rival_contacts[BOONTA_RIVAL_COUNT];
    unsigned int overtake_count;
    BoontaRaceSessionPhase session_phase;
} BoontaRaceState;

/* Renderer-owned chase-camera state, kept deterministic for host regression tests. */
typedef struct {
    float x, y, z;
} BoontaCameraVector;

typedef struct {
    BoontaCameraVector position;
    BoontaCameraVector target;
    int initialized;
} BoontaCameraState;

static inline void boonta_camera_state_reset(BoontaCameraState *state)
{
    if (state == NULL) return;
    state->position.x = state->position.y = state->position.z = 0.0f;
    state->target.x = state->target.y = state->target.z = 0.0f;
    state->initialized = 0;
}

static inline float boonta_camera_smoothing_alpha(float delta_seconds,
                                                   float response)
{
    if (!isfinite(delta_seconds) || delta_seconds <= 0.0f ||
        !isfinite(response) || response <= 0.0f) return 0.0f;
    if (delta_seconds > 0.05f) delta_seconds = 0.05f;
    if (response > 30.0f) response = 30.0f;
    return 1.0f - expf(-response * delta_seconds);
}

static inline void boonta_camera_state_update(BoontaCameraState *state,
                                               BoontaCameraVector desired_position,
                                               BoontaCameraVector desired_target,
                                               float delta_seconds,
                                               float response)
{
    float alpha;
    if (state == NULL) return;
    if (!isfinite(desired_position.x) || !isfinite(desired_position.y) ||
        !isfinite(desired_position.z) || !isfinite(desired_target.x) ||
        !isfinite(desired_target.y) || !isfinite(desired_target.z)) return;
    if (!state->initialized) {
        state->position = desired_position;
        state->target = desired_target;
        state->initialized = 1;
        return;
    }
    alpha = boonta_camera_smoothing_alpha(delta_seconds, response);
    state->position.x += (desired_position.x - state->position.x) * alpha;
    state->position.y += (desired_position.y - state->position.y) * alpha;
    state->position.z += (desired_position.z - state->position.z) * alpha;
    state->target.x += (desired_target.x - state->target.x) * alpha;
    state->target.y += (desired_target.y - state->target.y) * alpha;
    state->target.z += (desired_target.z - state->target.z) * alpha;
    if (!isfinite(state->position.x) || !isfinite(state->position.y) ||
        !isfinite(state->position.z) || !isfinite(state->target.x) ||
        !isfinite(state->target.y) || !isfinite(state->target.z)) {
        state->initialized = 0;
        boonta_camera_state_update(state, desired_position, desired_target,
                                   delta_seconds, response);
    }
}

/* Deterministic gameplay transitions shared by the native loop and host tests. */

/* Clamp finite simulation state; recover NaN/infinity without propagating it. */
static inline float boonta_clamp_finite_float(float value, float low, float high)
{
    if (!isfinite(value)) return 0.0f;
    if (value < low) return low;
    if (value > high) return high;
    return value;
}

/* Preserve 60 Hz tuning, compensate PAL/NTSC cadence and cap long stalls. */
static inline float boonta_frame_scale_from_delta(float delta_seconds)
{
    if (!(delta_seconds > 0.0f)) delta_seconds = 1.0f / 60.0f;
    if (delta_seconds > 0.05f) delta_seconds = 0.05f;
    return delta_seconds * 60.0f;
}

/* Invalid frame scales must never propagate NaN/infinity into simulation state. */
static inline float boonta_sanitize_frame_scale(float frame_scale)
{
    if (!isfinite(frame_scale) || frame_scale < 0.0f) return 0.0f;
    /* Match the 50 ms frame-delta cap: 0.05 s * 60 Hz = 3 simulation frames. */
    if (frame_scale > BOONTA_MAX_FRAME_SCALE) return BOONTA_MAX_FRAME_SCALE;
    return frame_scale;
}

static inline float boonta_speed_after_input_scaled(float speed, int accelerating,
                                                      int braking, float frame_scale)
{
    /* Recover deterministically from corrupted simulation state or timing. */
    if (!isfinite(speed)) speed = 0.0f;
    frame_scale = boonta_sanitize_frame_scale(frame_scale);
    if (accelerating) speed += 0.012f * frame_scale;
    else speed -= 0.003f * frame_scale;
    if (braking) speed -= 0.022f * frame_scale;
    if (speed < 0.0f) return 0.0f;
    if (speed > 1.0f) return 1.0f;
    return speed;
}

static inline float boonta_speed_after_input(float speed, int accelerating, int braking)
{
    return boonta_speed_after_input_scaled(speed, accelerating, braking, 1.0f);
}

/*
 * Racer-style pitch: a forward/up stick push or D-pad Up means nose-down. Pitching down
 * rewards risk with more forward travel but reduces steering authority; pitching
 * up trades speed for tighter control. Ignore small stick noise around center.
 * D-pad Up adds nose-down pitch (+0.7f) and D-pad Down adds nose-up pitch (-0.7f).
 */
static inline float boonta_pitch_input(float stick_y,
                                        int up_held,
                                        int down_held)
{
    float analog_pitch = 0.0f;
    float pitch;
    if (isfinite(stick_y)) {
        if (stick_y > 16.0f) {
            analog_pitch = boonta_clamp_finite_float((stick_y - 16.0f) / 111.0f, 0.0f, 1.0f);
        } else if (stick_y < -16.0f) {
            analog_pitch = boonta_clamp_finite_float((stick_y + 16.0f) / 112.0f, -1.0f, 0.0f);
        }
    }
    pitch = analog_pitch;
    if (down_held) pitch -= 0.7f;
    if (up_held) pitch += 0.7f;
    if (pitch < -1.0f) return -1.0f;
    if (pitch > 1.0f) return 1.0f;
    return pitch;
}

/* While pitching up (negative), steering grows up to +35%; nose-down loses 40%. */
static inline float boonta_steering_after_pitch(float steering, float pitch_down)
{
    float steering_scale;
    if (!isfinite(steering)) steering = 0.0f;
    if (!isfinite(pitch_down)) pitch_down = 0.0f;
    pitch_down = boonta_clamp_finite_float(pitch_down, -1.0f, 1.0f);
    steering = boonta_clamp_finite_float(steering, -1.0f, 1.0f);
    steering_scale = 1.0f - (pitch_down >= 0.0f ? 0.40f : 0.35f) * pitch_down;
    return boonta_clamp_finite_float(steering * steering_scale, -1.0f, 1.0f);
}
static inline int boonta_boost_should_activate(int x_held, int a_held, float boost)
{
    return isfinite(boost) && x_held && a_held && boost > 0.01f;
}
static inline float boonta_boost_after_frame_scaled(float boost, int active, float frame_scale)
{
    /* Recover corrupted resource state before arithmetic. */
    if (!isfinite(boost)) boost = 0.0f;
    frame_scale = boonta_sanitize_frame_scale(frame_scale);
    if (active) boost -= 0.0055f * frame_scale;
    else boost += 0.0015f * frame_scale;
    if (boost < 0.0f) return 0.0f;
    if (boost > 1.0f) return 1.0f;
    return boost;
}

static inline float boonta_boost_after_frame(float boost, int active)
{
    return boonta_boost_after_frame_scaled(boost, active, 1.0f);
}
/* Boost heat rises while engaged and cools while the boost is released. */
static inline float boonta_engine_heat_after_frame_scaled(float heat, int active,
                                                           float frame_scale)
{
    /* Heat follows the same finite-state contract as boost and speed. */
    if (!isfinite(heat)) heat = 0.0f;
    frame_scale = boonta_sanitize_frame_scale(frame_scale);
    if (active) heat += 0.0065f * frame_scale;
    else heat -= 0.0045f * frame_scale;
    if (heat < 0.0f) return 0.0f;
    if (heat > 1.0f) return 1.0f;
    return heat;
}

static inline float boonta_engine_heat_after_frame(float heat, int active)
{
    return boonta_engine_heat_after_frame_scaled(heat, active, 1.0f);
}

/* Latch an overheat until the engine cools to 60%; this avoids rapid toggling. */
static inline int boonta_boost_overheated_after_frame(int overheated, float heat)
{
    if (overheated) return heat > 0.60f;
    return heat >= 0.98f;
}

static inline int boonta_boost_should_activate_with_heat(int x_held, int a_held,
                                                           float boost, float heat,
                                                           int overheated)
{
    return isfinite(heat) && !overheated && heat < 0.98f &&
           boonta_boost_should_activate(x_held, a_held, boost);
}
/* Wall-clock elapsed time updates only while race simulation is active.
 * Clamp one stalled frame to one second to avoid absurd timer jumps. */
static inline float boonta_elapsed_after_frame(float elapsed, float delta_seconds,
                                               int active)
{
    if (!isfinite(elapsed) || elapsed < 0.0f) elapsed = 0.0f;
    if (!active || !isfinite(delta_seconds) || delta_seconds <= 0.0f) return elapsed;
    if (delta_seconds > 1.0f) delta_seconds = 1.0f;
    return elapsed + delta_seconds;
}

/* Keep the best positive lap; invalid or incomplete laps never replace it. */
static inline float boonta_best_lap_after_finish(float best_seconds,
                                                 float completed_lap_seconds)
{
    if (!isfinite(completed_lap_seconds) || completed_lap_seconds <= 0.0f) {
        return isfinite(best_seconds) && best_seconds > 0.0f ? best_seconds : 0.0f;
    }
    if (!isfinite(best_seconds) || best_seconds <= 0.0f ||
        completed_lap_seconds < best_seconds) {
        return completed_lap_seconds;
    }
    return best_seconds;
}

/*
 * Store one completed split for the current one-based lap number. A split is
 * immutable once recorded, and invalid/duplicate calls cannot corrupt results.
 */
static inline int boonta_race_record_lap_time(BoontaRaceState *state,
                                              float lap_seconds)
{
    unsigned int lap_index;
    unsigned int lap_bit;

    if (state == NULL ||
        state->session_phase != BOONTA_RACE_SESSION_ACTIVE ||
        state->lap_count == 0U ||
        state->lap_count > BOONTA_RACE_LAP_CAPACITY ||
        !isfinite(lap_seconds) || lap_seconds <= 0.0f) {
        return 0;
    }

    lap_index = state->lap_count - 1U;
    lap_bit = 1U << lap_index;
    if ((state->lap_times_recorded_mask & lap_bit) != 0U) return 0;

    state->lap_times[lap_index] = lap_seconds;
    state->lap_times_recorded_mask |= lap_bit;
    return 1;
}

/* Normalize steering; filter analog noise in [-16, 16] and rescale smoothly. */
static inline float boonta_steering_input(float stick_x,
                                          int left_held,
                                          int right_held)
{
    float analog_steering = 0.0f;
    float steering;
    if (isfinite(stick_x)) {
        if (stick_x > 16.0f) {
            analog_steering = boonta_clamp_finite_float((stick_x - 16.0f) / 111.0f, 0.0f, 1.0f);
        } else if (stick_x < -16.0f) {
            analog_steering = boonta_clamp_finite_float((stick_x + 16.0f) / 112.0f, -1.0f, 0.0f);
        }
    }
    steering = analog_steering;
    if (left_held) steering -= 0.7f;
    if (right_held) steering += 0.7f;
    if (steering < -1.0f) return -1.0f;
    if (steering > 1.0f) return 1.0f;
    return steering;
}

/* Match steering inertia and damping to elapsed time, with legacy 60 Hz wrappers. */
static inline float boonta_lateral_velocity_after_steering_scaled(float lateral_velocity,
                                                                    float steering,
                                                                    float speed,
                                                                    float frame_scale)
{
    if (!isfinite(lateral_velocity)) lateral_velocity = 0.0f;
    if (!isfinite(steering)) steering = 0.0f;
    speed = boonta_clamp_finite_float(speed, 0.0f, 1.0f);
    frame_scale = boonta_sanitize_frame_scale(frame_scale);
    lateral_velocity += steering * (0.0018f + speed * 0.0030f) * frame_scale;
    lateral_velocity *= powf(0.92f, frame_scale);
    if (!isfinite(lateral_velocity)) return 0.0f;
    if (lateral_velocity < -BOONTA_MAX_LATERAL_VELOCITY) return -BOONTA_MAX_LATERAL_VELOCITY;
    if (lateral_velocity > BOONTA_MAX_LATERAL_VELOCITY) return BOONTA_MAX_LATERAL_VELOCITY;
    return lateral_velocity;
}

static inline float boonta_lateral_velocity_after_steering(float lateral_velocity,
                                                            float steering,
                                                            float speed)
{
    return boonta_lateral_velocity_after_steering_scaled(
        lateral_velocity, steering, speed, 1.0f);
}

/*
 * Slide / drift mode can be initiated with digital L/R trigger buttons or
 * analog trigger pulls exceeding the threshold.
 */
static inline int boonta_slide_input(int trigger_l_held,
                                     int trigger_r_held,
                                     unsigned char trigger_l_analog,
                                     unsigned char trigger_r_analog)
{
    if (trigger_l_held || trigger_r_held) {
        return 1;
    }
    if (trigger_l_analog >= 40U || trigger_r_analog >= 40U) {
        return 1;
    }
    return 0;
}

/*
 * Holding slide increases turn impulse while reducing lateral grip. That makes
 * a corner easier to initiate but lets sideways drift persist after release.
 */
static inline float boonta_lateral_velocity_after_steering_slide_scaled(
    float lateral_velocity, float steering, float speed, int slide_active,
    float frame_scale)
{
    if (!slide_active) {
        return boonta_lateral_velocity_after_steering_scaled(
            lateral_velocity, steering, speed, frame_scale);
    }
    if (!isfinite(lateral_velocity)) lateral_velocity = 0.0f;
    if (!isfinite(steering)) steering = 0.0f;
    speed = boonta_clamp_finite_float(speed, 0.0f, 1.0f);
    frame_scale = boonta_sanitize_frame_scale(frame_scale);
    lateral_velocity += steering * (0.0018f + speed * 0.0030f) *
                        1.35f * frame_scale;
    lateral_velocity *= powf(0.965f, frame_scale);
    if (!isfinite(lateral_velocity)) return 0.0f;
    return boonta_clamp_finite_float(lateral_velocity, -BOONTA_MAX_LATERAL_VELOCITY, BOONTA_MAX_LATERAL_VELOCITY);
}

static inline float boonta_lateral_velocity_after_steering_slide(
    float lateral_velocity, float steering, float speed, int slide_active)
{
    return boonta_lateral_velocity_after_steering_slide_scaled(
        lateral_velocity, steering, speed, slide_active, 1.0f);
}

static inline float boonta_lateral_position_after_frame(float lateral_position,
                                                         float lateral_velocity,
                                                         float frame_scale)
{
    if (!isfinite(lateral_position)) lateral_position = 0.0f;
    if (!isfinite(lateral_velocity)) lateral_velocity = 0.0f;
    frame_scale = boonta_sanitize_frame_scale(frame_scale);
    {
        const float next_position = lateral_position + lateral_velocity * frame_scale;
        return isfinite(next_position) ? next_position : lateral_position;
    }
}

/* Shared distance integration used by both the native loop and host simulation. */
static inline float boonta_distance_after_frame_scaled(float distance, float speed,
                                                        int boost_active, float frame_scale)
{
    if (!isfinite(distance) || distance < 0.0f) distance = 0.0f;
    speed = boonta_clamp_finite_float(speed, 0.0f, 1.0f);
    frame_scale = boonta_sanitize_frame_scale(frame_scale);
    {
        const float next_distance = distance + speed * (boost_active ? 0.22f : 0.14f) * frame_scale;
        return isfinite(next_distance) && next_distance >= 0.0f ? next_distance : 0.0f;
    }
}

static inline float boonta_distance_after_frame(float distance, float speed, int boost_active)
{
    return boonta_distance_after_frame_scaled(distance, speed, boost_active, 1.0f);
}

/* Apply the pitch trade-off to forward progress without corrupting the HUD's 0..1 speed state. */
static inline float boonta_distance_after_pitch_scaled(float distance, float speed,
                                                        int boost_active, float pitch_down,
                                                        float frame_scale)
{
    float motion_scale;
    float next_distance;
    if (!isfinite(distance) || distance < 0.0f) distance = 0.0f;
    speed = boonta_clamp_finite_float(speed, 0.0f, 1.0f);
    pitch_down = boonta_clamp_finite_float(pitch_down, -1.0f, 1.0f);
    frame_scale = boonta_sanitize_frame_scale(frame_scale);
    motion_scale = 1.0f + pitch_down * 0.12f;
    next_distance = distance + speed * (boost_active ? 0.22f : 0.14f) *
                    motion_scale * frame_scale;
    return isfinite(next_distance) && next_distance >= distance ? next_distance : distance;
}

/* Camera-relative course geometry uses these helpers to scroll continuously. */
static inline float boonta_track_scroll_offset(float distance, float segment_length)
{
    float offset;
    if (!isfinite(distance) || distance < 0.0f ||
        !isfinite(segment_length) || segment_length <= 0.0f) return 0.0f;
    offset = fmodf(distance, segment_length);
    return isfinite(offset) && offset >= 0.0f ? offset : 0.0f;
}

static inline unsigned int boonta_track_section_index(float distance, float segment_length)
{
    float sections;
    if (!isfinite(distance) || distance < 0.0f ||
        !isfinite(segment_length) || segment_length <= 0.0f) return 0U;
    sections = floorf(distance / segment_length);
    /* Saturation is safer than an out-of-range float-to-integer conversion in a very long session. */
    if (sections > 2000000000.0f) return 2000000000U;
    return (unsigned int)sections;
}

static inline float boonta_track_phase(float distance, float camera_relative_z)
{
    if (!isfinite(distance) || !isfinite(camera_relative_z)) return 0.0f;
    return distance - camera_relative_z;
}

static inline int boonta_lap_was_crossed(float previous_distance, float current_distance, float lap_distance)
{
    /* Reject NaN/infinity before float-to-unsigned conversion (undefined behavior
     * for non-finite or out-of-range values). A corrupt frame must not invent laps. */
    if (!isfinite(previous_distance) || !isfinite(current_distance) ||
        !isfinite(lap_distance) || lap_distance <= 0.0f ||
        previous_distance < 0.0f || current_distance < previous_distance) {
        return 0;
    }
    {
        const float previous_lap_index = floorf(previous_distance / lap_distance);
        const float current_lap_index = floorf(current_distance / lap_distance);

        /* Division can overflow to +infinity even when every input is finite.
         * If distance advanced and the current index overflowed, a crossing
         * occurred; comparing +infinity with +infinity alone would miss it. */
        return current_lap_index > previous_lap_index ||
               (isinf(current_lap_index) && current_distance > previous_distance);
    }
}

static inline unsigned int boonta_lap_count_after_frame(unsigned int lap_count,
                                                         float previous_distance,
                                                         float current_distance,
                                                         float lap_distance)
{
    double previous_lap_index;
    double current_lap_index;
    double crossed_laps;
    unsigned int remaining_laps;

    if (!isfinite(previous_distance) || !isfinite(current_distance) ||
        !isfinite(lap_distance) || lap_distance <= 0.0f ||
        previous_distance < 0.0f || current_distance < previous_distance) {
        return lap_count;
    }

    previous_lap_index = floor((double)previous_distance / (double)lap_distance);
    current_lap_index = floor((double)current_distance / (double)lap_distance);
    crossed_laps = current_lap_index - previous_lap_index;
    if (!(crossed_laps >= 1.0)) return lap_count;

    remaining_laps = 0xffffffffU - lap_count;
    if (crossed_laps >= (double)remaining_laps) return 0xffffffffU;
    return lap_count + (unsigned int)crossed_laps;
}

static inline int boonta_race_is_finished(unsigned int lap_count, unsigned int lap_limit)
{
    return lap_limit > 0U && lap_count >= lap_limit;
}

/* Start transitions ready -> active and active <-> paused; results are immutable. */
static inline void boonta_race_session_start_press(BoontaRaceState *state)
{
    if (state == NULL) return;

    switch (state->session_phase) {
    case BOONTA_RACE_SESSION_READY:
        state->session_phase = BOONTA_RACE_SESSION_ACTIVE;
        break;
    case BOONTA_RACE_SESSION_ACTIVE:
        state->session_phase = BOONTA_RACE_SESSION_PAUSED;
        break;
    case BOONTA_RACE_SESSION_PAUSED:
        state->session_phase = BOONTA_RACE_SESSION_ACTIVE;
        break;
    case BOONTA_RACE_SESSION_RESULTS:
        /* Results remain stable; the input loop routes Start through full reset. */
        break;
    default:
        state->session_phase = BOONTA_RACE_SESSION_READY;
        break;
    }
}

/*
 * Live race position comes from route progress, not the overtake counter.
 * A finisher remains ahead of racers that have not crossed the finish line.
 */
static inline unsigned int boonta_race_current_position(const BoontaRaceState *state)
{
    unsigned int position = 1U;
    unsigned int i;

    if (state == NULL) return 0U;
    for (i = 0U; i < BOONTA_RIVAL_COUNT; ++i) {
        const unsigned int bit = 1U << i;
        if ((state->rival_finished_mask & bit) != 0U ||
            (isfinite(state->rival_progress[i]) &&
             isfinite(state->route_progress) &&
             state->rival_progress[i] > state->route_progress)) {
            ++position;
        }
    }
    return position;
}

/* A rival records exactly one finish time after reaching the race-distance goal. */
static inline int boonta_rival_record_finish(BoontaRaceState *state,
                                              unsigned int rival_index,
                                              float finish_distance,
                                              float elapsed_seconds)
{
    unsigned int finish_bit;

    if (state == NULL || state->session_phase != BOONTA_RACE_SESSION_ACTIVE ||
        rival_index >= BOONTA_RIVAL_COUNT ||
        !isfinite(finish_distance) || finish_distance <= 0.0f ||
        !isfinite(elapsed_seconds) || elapsed_seconds <= 0.0f ||
        !isfinite(state->rival_progress[rival_index]) ||
        state->rival_progress[rival_index] < finish_distance) {
        return 0;
    }

    finish_bit = 1U << rival_index;
    if ((state->rival_finished_mask & finish_bit) != 0U) return 0;
    state->rival_finish_seconds[rival_index] = elapsed_seconds;
    state->rival_finished_mask |= finish_bit;
    return 1;
}

/*
 * Classify only measured race state at the player's finish frame.
 * Recorded finishers are ordered by finish time (equal times tie); rivals that
 * have not yet crossed the line are ranked only when their captured route
 * progress is strictly ahead of the player's captured finish progress.
 */
static inline unsigned int boonta_race_finish_position_at(
    const BoontaRaceState *state, float player_finish_seconds)
{
    unsigned int position = 1U;
    unsigned int i;

    if (state == NULL || !isfinite(player_finish_seconds) ||
        player_finish_seconds <= 0.0f) {
        return 0U;
    }

    for (i = 0U; i < BOONTA_RIVAL_COUNT; ++i) {
        const unsigned int bit = 1U << i;
        const float rival_seconds = state->rival_finish_seconds[i];
        const float rival_progress = state->rival_finish_progress[i];
        if ((state->rival_finished_mask & bit) != 0U) {
            if (isfinite(rival_seconds) && rival_seconds > 0.0f &&
                rival_seconds < player_finish_seconds) {
                ++position;
            }
        } else if (isfinite(state->player_finish_progress) &&
                   state->player_finish_progress >= 0.0f &&
                   isfinite(rival_progress) && rival_progress >= 0.0f &&
                   rival_progress > state->player_finish_progress) {
            ++position;
        }
    }
    return position;
}

/* Only an active session may finish; reaching the lap limit freezes run state. */
static inline void boonta_race_session_finish_if_complete(BoontaRaceState *state,
                                                          unsigned int lap_limit)
{
    if (state == NULL || state->session_phase != BOONTA_RACE_SESSION_ACTIVE ||
        !boonta_race_is_finished(state->lap_count, lap_limit)) {
        return;
    }

    state->player_finish_seconds = state->race_seconds;
    state->player_finish_progress = isfinite(state->route_progress) &&
        state->route_progress >= 0.0f ? state->route_progress : NAN;
    {
        unsigned int i;
        for (i = 0U; i < BOONTA_RIVAL_COUNT; ++i) {
            state->rival_finish_progress[i] =
                isfinite(state->rival_progress[i]) && state->rival_progress[i] >= 0.0f
                    ? state->rival_progress[i] : NAN;
        }
    }
    state->finish_position = boonta_race_finish_position_at(
        state, state->player_finish_seconds);
    state->session_phase = BOONTA_RACE_SESSION_RESULTS;
    state->speed = 0.0f;
    state->boost_active = 0;
    state->slide_active = 0;
    state->lap_seconds = state->last_lap_seconds;
}

/* Main-loop simulation and clocks advance only while a race is active. */
static inline int boonta_race_session_should_advance(const BoontaRaceState *state)
{
    return state != NULL && state->session_phase == BOONTA_RACE_SESSION_ACTIVE;
}


enum {
    BOONTA_RIVAL_EVENT_NONE = 0,
    BOONTA_RIVAL_EVENT_COLLISION = 1,
    BOONTA_RIVAL_EVENT_OVERTAKE = 2
};

/*
 * Compact per-rival encounter memory for the Nemesis layer. Scores saturate
 * instead of wrapping, and only completed close encounters are recorded.
 */
#define BOONTA_RIVAL_RIVALRY_MAX 100U

static inline unsigned int boonta_rival_rivalry_after_event(
    unsigned int current_score, int rival_event)
{
    unsigned int increase;
    if (current_score > BOONTA_RIVAL_RIVALRY_MAX) {
        current_score = BOONTA_RIVAL_RIVALRY_MAX;
    }
    if (rival_event == BOONTA_RIVAL_EVENT_COLLISION) {
        increase = 10U;
    } else if (rival_event == BOONTA_RIVAL_EVENT_OVERTAKE) {
        increase = 7U;
    } else {
        increase = 0U;
    }
    if (increase > BOONTA_RIVAL_RIVALRY_MAX - current_score) {
        return BOONTA_RIVAL_RIVALRY_MAX;
    }
    return current_score + increase;
}

static inline void boonta_rival_memory_record_event(
    BoontaRaceState *state, unsigned int rival_index, int rival_event)
{
    if (state == NULL || rival_index >= BOONTA_RIVAL_COUNT) return;
    if (rival_event != BOONTA_RIVAL_EVENT_COLLISION &&
        rival_event != BOONTA_RIVAL_EVENT_OVERTAKE) return;

    state->rival_rivalry[rival_index] = boonta_rival_rivalry_after_event(
        state->rival_rivalry[rival_index], rival_event);
    if (rival_event == BOONTA_RIVAL_EVENT_COLLISION) {
        if (state->rival_contacts[rival_index] < 0xffffffffU) {
            ++state->rival_contacts[rival_index];
        }
    } else if (state->rival_overtakes[rival_index] < 0xffffffffU) {
        ++state->rival_overtakes[rival_index];
    }
}

/* Three procedural rivals keep a readable stagger in the scrolling-course demo. */
static inline float boonta_rival_initial_z(unsigned int rival_index)
{
    return -18.0f - (float)rival_index * 16.0f;
}

static inline float boonta_rival_initial_speed(unsigned int rival_index)
{
    return 0.56f + (float)(rival_index % BOONTA_RIVAL_COUNT) * 0.06f;
}

/* Rivals share the player's world-distance coordinate; Z is only a camera view. */
static inline float boonta_rival_initial_progress(unsigned int rival_index)
{
    return 4.0f - boonta_rival_initial_z(rival_index);
}

/* Map route-relative lateral steering onto the cursor's left/right convention. */
static inline int boonta_route_branch_direction_from_steering(
    float steering, float steering_deadzone)
{
    if (!isfinite(steering) || !isfinite(steering_deadzone) ||
        steering_deadzone < 0.0f) {
        return 0;
    }
    if (steering < -steering_deadzone) return -1;
    if (steering > steering_deadzone) return 1;
    return 0;
}

/* Convert normalized route-cursor state into the race's cumulative distance axis. */
static inline int boonta_rival_progress_from_cursor_state(
    unsigned int completed_laps, float lap_progress, float lap_distance,
    float *progress_out)
{
    float progress;
    if (progress_out != NULL) *progress_out = 0.0f;
    if (progress_out == NULL || !isfinite(lap_progress) ||
        lap_progress < 0.0f || lap_progress > 1.0f ||
        !isfinite(lap_distance) || lap_distance <= 0.0f) {
        return 0;
    }
    progress = ((float)completed_laps + lap_progress) * lap_distance;
    if (!isfinite(progress) || progress < 0.0f) return 0;
    *progress_out = progress;
    return 1;
}

/*
 * Advance a route cursor and its two race-space coordinates as one transaction.
 * Work on a private cursor copy; neither the cursor nor output coordinates are
 * committed unless movement, lap conversion and cumulative-distance checks pass.
 */
static inline int boonta_rival_advance_cursor_transaction(
    BoontaRouteCursor *cursor, float distance_delta,
    float current_route_distance, float lap_distance,
    float *next_route_distance_out, float *next_progress_out)
{
    BoontaRouteCursor candidate;
    float lap_progress = 0.0f;
    float next_route_distance;
    float next_progress = 0.0f;

    if (next_route_distance_out != NULL) *next_route_distance_out = 0.0f;
    if (next_progress_out != NULL) *next_progress_out = 0.0f;
    if (cursor == NULL || next_route_distance_out == NULL ||
        next_progress_out == NULL || !isfinite(distance_delta) ||
        distance_delta < 0.0f || !isfinite(current_route_distance) ||
        current_route_distance < 0.0f || !isfinite(lap_distance) ||
        lap_distance <= 0.0f) {
        return 0;
    }

    next_route_distance = current_route_distance + distance_delta;
    if (!isfinite(next_route_distance)) return 0;

    candidate = *cursor;
    if (boonta_route_cursor_move(&candidate, distance_delta, NULL, 0U) !=
            BOONTA_ROUTE_CURSOR_OK ||
        boonta_route_cursor_lap_progress(&candidate, &lap_progress) !=
            BOONTA_ROUTE_CURSOR_OK ||
        !boonta_rival_progress_from_cursor_state(
            candidate.completed_laps, lap_progress, lap_distance,
            &next_progress)) {
        return 0;
    }

    *cursor = candidate;
    *next_route_distance_out = next_route_distance;
    *next_progress_out = next_progress;
    return 1;
}

/* Race finish goal is relative to the cursor-derived grid progress. */
static inline float boonta_rival_finish_progress(float start_progress,
                                                  float lap_distance,
                                                  unsigned int lap_limit)
{
    float finish_progress;
    if (!isfinite(start_progress) || start_progress < 0.0f ||
        !isfinite(lap_distance) || lap_distance <= 0.0f ||
        lap_limit == 0U) return 0.0f;
    finish_progress = start_progress + lap_distance * (float)lap_limit;
    return isfinite(finish_progress) && finish_progress > 0.0f
        ? finish_progress : 0.0f;
}

static inline float boonta_rival_progress_after_frame(float progress,
                                                        float speed,
                                                        float frame_scale)
{
    float next_progress;
    if (!isfinite(progress) || progress < 0.0f) progress = 0.0f;
    speed = boonta_clamp_finite_float(speed, 0.0f, 1.0f);
    frame_scale = boonta_sanitize_frame_scale(frame_scale);
    next_progress = progress + speed * 0.14f * frame_scale;
    return isfinite(next_progress) && next_progress >= progress
        ? next_progress : progress;
}

static inline float boonta_rival_relative_z_from_progress(float player_progress,
                                                           float rival_progress)
{
    float relative_z;
    if (!isfinite(player_progress) || player_progress < 0.0f ||
        !isfinite(rival_progress) || rival_progress < 0.0f) return 0.0f;
    relative_z = 4.0f + player_progress - rival_progress;
    return isfinite(relative_z) ? relative_z : 0.0f;
}


/*
 * Reset every gameplay value affected by the Y-button restart, including the
 * best-lap display and opponent spacing. Renderer/camera caches are derived again
 * by draw_frame(); this helper intentionally owns only race simulation state.
 */
static inline void boonta_race_state_reset(BoontaRaceState *state)
{
    unsigned int i;
    if (state == 0) return;

    state->distance = 0.0f;
    state->route_progress = 0.0f;
    state->lap_count = 0U;
    state->race_seconds = 0.0f;
    state->lap_seconds = 0.0f;
    state->last_lap_seconds = 0.0f;
    state->best_lap_seconds = 0.0f;
    state->lap_times_recorded_mask = 0U;
    state->player_finish_seconds = 0.0f;
    state->player_finish_progress = 0.0f;
    state->finish_position = 0U;
    state->rival_finished_mask = 0U;
    for (i = 0U; i < BOONTA_RACE_LAP_CAPACITY; ++i) {
        state->lap_times[i] = 0.0f;
    }
    state->speed = 0.0f;
    state->pitch_down = 0.0f;
    state->player_lateral = 0.0f;
    state->lateral_velocity = 0.0f;
    state->boost = 1.0f;
    state->engine_heat = 0.0f;
    state->boost_overheated = 0;
    state->boost_active = 0;
    state->slide_active = 0;
    state->overtake_count = 0U;
    state->session_phase = BOONTA_RACE_SESSION_READY;
    for (i = 0U; i < BOONTA_RIVAL_COUNT; ++i) {
        state->rival_z[i] = boonta_rival_initial_z(i);
        state->rival_progress[i] = boonta_rival_initial_progress(i);
        state->rival_start_progress[i] = boonta_rival_initial_progress(i);
        state->rival_finish_seconds[i] = 0.0f;
        state->rival_finish_progress[i] = 0.0f;
        state->rival_lateral[i] = 0.0f;
        state->rival_speed[i] = boonta_rival_initial_speed(i);
        state->rival_rivalry[i] = 0U;
        state->rival_overtakes[i] = 0U;
        state->rival_contacts[i] = 0U;
    }
}

static inline float boonta_rival_z_after_frame(float rival_z, float speed, float frame_scale)
{
    if (!isfinite(rival_z)) rival_z = -18.0f;
    speed = boonta_clamp_finite_float(speed, 0.0f, 1.0f);
    frame_scale = boonta_sanitize_frame_scale(frame_scale);
    {
        const float next_z = rival_z + (0.035f + speed * 0.045f) * frame_scale;
        return isfinite(next_z) ? next_z : -18.0f;
    }
}

static inline int boonta_rival_event(float rival_z,
                                     float player_lateral,
                                     float rival_lateral)
{
    if (!isfinite(rival_z) || !isfinite(player_lateral) || !isfinite(rival_lateral)) {
        return BOONTA_RIVAL_EVENT_NONE;
    }
    if (rival_z > -1.0f && rival_z < 1.8f) {
        float lateral_gap = player_lateral - rival_lateral;
        if (lateral_gap < 0.0f) lateral_gap = -lateral_gap;
        return lateral_gap < 0.92f
            ? BOONTA_RIVAL_EVENT_COLLISION
            : BOONTA_RIVAL_EVENT_OVERTAKE;
    }
    if (rival_z >= 1.8f) return BOONTA_RIVAL_EVENT_OVERTAKE;
    return BOONTA_RIVAL_EVENT_NONE;
}

/* Trigger contacts/passes on entry to a window, not for every overlapping frame. */
static inline int boonta_rival_event_after_frame(float previous_z,
                                                  float current_z,
                                                  float player_lateral,
                                                  float rival_lateral)
{
    float lateral_gap;
    int entered_contact_window;

    if (!isfinite(previous_z) || !isfinite(current_z) ||
        !isfinite(player_lateral) || !isfinite(rival_lateral)) {
        return BOONTA_RIVAL_EVENT_NONE;
    }
    lateral_gap = player_lateral - rival_lateral;
    if (lateral_gap < 0.0f) lateral_gap = -lateral_gap;
    entered_contact_window =
        ((previous_z <= -1.0f && current_z > -1.0f && current_z < 1.8f) ||
         (previous_z >= 1.8f && current_z < 1.8f && current_z > -1.0f));
    if (entered_contact_window && lateral_gap < 0.92f) {
        return BOONTA_RIVAL_EVENT_COLLISION;
    }
    if (previous_z < 1.8f && current_z >= 1.8f) {
        return BOONTA_RIVAL_EVENT_OVERTAKE;
    }
    return BOONTA_RIVAL_EVENT_NONE;
}

static inline unsigned int boonta_overtake_count_after_event(unsigned int current_count)
{
    return current_count < 0xffffffffU ? current_count + 1U : 0xffffffffU;
}

static inline float boonta_speed_after_rival_contact(float speed)
{
    speed = boonta_clamp_finite_float(speed, 0.0f, 1.0f);
    speed -= 0.28f;
    if (speed < 0.0f) return 0.0f;
    if (speed > 1.0f) return 1.0f;
    return speed;
}

static inline float boonta_rival_contact_nudge(float player_lateral,
                                                float rival_lateral)
{
    if (!isfinite(player_lateral) || !isfinite(rival_lateral)) return 0.0f;
    return player_lateral <= rival_lateral ? -0.035f : 0.035f;
}

/* Shared by runtime and host tests: reject invalid state and bound collision drift. */
static inline float boonta_lateral_velocity_after_rival_contact(float lateral_velocity,
                                                                 float player_lateral,
                                                                 float rival_lateral)
{
    if (!isfinite(lateral_velocity)) lateral_velocity = 0.0f;
    if (!isfinite(player_lateral) || !isfinite(rival_lateral)) {
        return boonta_clamp_finite_float(lateral_velocity, -BOONTA_MAX_LATERAL_VELOCITY, BOONTA_MAX_LATERAL_VELOCITY);
    }
    return boonta_clamp_finite_float(
        lateral_velocity + boonta_rival_contact_nudge(player_lateral, rival_lateral),
        -BOONTA_MAX_LATERAL_VELOCITY, BOONTA_MAX_LATERAL_VELOCITY);
}


/*
 * The current GX demo intentionally bounds effective road width for readable
 * geometry. Keep collision coordinates in the same width space as the rendered
 * road; the neutral track format can legally contain widths outside this range.
 */
#define BOONTA_REFERENCE_ROAD_HALF_WIDTH 3.6f
#define BOONTA_MIN_ROAD_HALF_WIDTH 2.2f
#define BOONTA_MAX_ROAD_HALF_WIDTH 4.8f
/* Keep this offset identical to the outer position of the rendered GX rails. */
#define BOONTA_RAIL_OUTER_OFFSET 0.28f

static inline float boonta_effective_road_half_width(float authored_half_width)
{
    if (!isfinite(authored_half_width)) return BOONTA_REFERENCE_ROAD_HALF_WIDTH;
    if (authored_half_width < BOONTA_MIN_ROAD_HALF_WIDTH) {
        return BOONTA_MIN_ROAD_HALF_WIDTH;
    }
    if (authored_half_width > BOONTA_MAX_ROAD_HALF_WIDTH) {
        return BOONTA_MAX_ROAD_HALF_WIDTH;
    }
    return authored_half_width;
}

static inline float boonta_normalize_road_lateral(float lateral,
                                                   float authored_half_width)
{
    float normalized;
    if (!isfinite(lateral)) return 0.0f;
    normalized = lateral * BOONTA_REFERENCE_ROAD_HALF_WIDTH /
        boonta_effective_road_half_width(authored_half_width);
    return isfinite(normalized) ? normalized : 0.0f;
}

static inline float boonta_restore_road_lateral(float normalized_lateral,
                                                 float authored_half_width)
{
    float lateral;
    if (!isfinite(normalized_lateral)) return 0.0f;
    lateral = normalized_lateral *
        boonta_effective_road_half_width(authored_half_width) /
        BOONTA_REFERENCE_ROAD_HALF_WIDTH;
    return isfinite(lateral) ? lateral : 0.0f;
}

/* Keep the demo's existing off-road and rail-edge response independently testable. */
static inline float boonta_abs_float(float value)
{
    if (!isfinite(value)) return 0.0f;
    return value < 0.0f ? -value : value;
}

static inline float boonta_speed_after_offroad_scaled(float speed, float player_lateral,
                                                       float frame_scale)
{
    speed = boonta_clamp_finite_float(speed, 0.0f, 1.0f);
    if (!isfinite(player_lateral)) player_lateral = 0.0f;
    frame_scale = boonta_sanitize_frame_scale(frame_scale);
    const float distance_from_center = boonta_abs_float(player_lateral);
    /*
     * player_lateral is normalized to BOONTA_REFERENCE_ROAD_HALF_WIDTH before
     * reaching this helper. Start off-road drag only outside that visible road
     * edge; a fixed 3.15f threshold starts slowing the pod while it is still on
     * the road and disagrees with the rendered half-width (3.6f).
     */
    if (distance_from_center > BOONTA_REFERENCE_ROAD_HALF_WIDTH) {
        const float excess = distance_from_center - BOONTA_REFERENCE_ROAD_HALF_WIDTH;
        speed -= (0.008f + excess * 0.012f) * frame_scale;
    }
    if (speed < 0.0f) return 0.0f;
    if (speed > 1.0f) return 1.0f;
    return speed;
}

static inline float boonta_speed_after_offroad(float speed, float player_lateral)
{
    return boonta_speed_after_offroad_scaled(speed, player_lateral, 1.0f);
}

/*
 * Lateral coordinates have already been normalized to the 3.6-unit reference
 * road. Convert the rendered rail's outer line (effective half-width + offset)
 * into that same coordinate space so narrow/wide authored tracks collide at the
 * visible rail rather than at a fixed, width-dependent physical location.
 */
static inline float boonta_normalized_rail_limit(float authored_half_width)
{
    const float effective_half_width =
        boonta_effective_road_half_width(authored_half_width);
    const float rail_outer_lateral =
        effective_half_width + BOONTA_RAIL_OUTER_OFFSET;
    const float limit = rail_outer_lateral *
        BOONTA_REFERENCE_ROAD_HALF_WIDTH / effective_half_width;
    return isfinite(limit) ? limit : (BOONTA_REFERENCE_ROAD_HALF_WIDTH + BOONTA_RAIL_OUTER_OFFSET);
}

static inline int boonta_is_past_rail(float player_lateral,
                                      float authored_half_width)
{
    return isfinite(player_lateral) &&
        boonta_abs_float(player_lateral) >
            boonta_normalized_rail_limit(authored_half_width);
}

static inline float boonta_lateral_after_rail_contact(float player_lateral,
                                                       float authored_half_width)
{
    const float limit = boonta_normalized_rail_limit(authored_half_width);
    if (!isfinite(player_lateral)) return 0.0f;
    if (player_lateral > limit) return limit;
    if (player_lateral < -limit) return -limit;
    return player_lateral;
}

static inline float boonta_lateral_velocity_after_rail_contact(float lateral_velocity)
{
    if (!isfinite(lateral_velocity)) return 0.0f;
    return boonta_clamp_finite_float(lateral_velocity * -0.35f, -BOONTA_MAX_LATERAL_VELOCITY, BOONTA_MAX_LATERAL_VELOCITY);
}

/*
 * Keep one maximum simulated lateral step beyond the widest rendered rail.
 * This is a temporary safety bound only: width-aware collision resolves the
 * position back to the local rail line in the same frame. A fixed +/-4 bound
 * makes the rails unreachable when road half-width exceeds four units.
 */
#define BOONTA_PLAYER_LATERAL_GUARD \
    (BOONTA_MAX_ROAD_HALF_WIDTH + BOONTA_RAIL_OUTER_OFFSET + \
     BOONTA_MAX_LATERAL_VELOCITY * BOONTA_MAX_FRAME_SCALE)

static inline float boonta_clamp_player_lateral(float lateral_position)
{
    if (!isfinite(lateral_position)) return 0.0f;
    return boonta_clamp_finite_float(
        lateral_position, -BOONTA_PLAYER_LATERAL_GUARD, BOONTA_PLAYER_LATERAL_GUARD);
}


/*
 * Small deterministic championship ledger. Kept separate from BoontaRaceState:
 * restarting a race must never erase season progression. The caller can serialize
 * this plain-data structure when a save/profile layer is introduced.
 */
typedef struct {
    unsigned int points;
    unsigned int races_completed;
    unsigned int wins;
    unsigned int podiums;
    unsigned int best_finish; /* 0 means no classified finish yet. */
} BoontaChampionshipStanding;

static inline unsigned int boonta_championship_points_for_position(
    unsigned int finish_position)
{
    static const unsigned int points_by_position[10] = {
        15U, 12U, 10U, 8U, 6U, 5U, 4U, 3U, 2U, 1U
    };
    if (finish_position == 0U || finish_position > 10U) return 0U;
    return points_by_position[finish_position - 1U];
}

static inline unsigned int boonta_unsigned_saturating_add(
    unsigned int value, unsigned int increment)
{
    return increment > 0xffffffffU - value
        ? 0xffffffffU : value + increment;
}

/* Invalid/unclassified positions are ignored rather than counted as finishes. */
static inline void boonta_championship_record_result(
    BoontaChampionshipStanding *standing, unsigned int finish_position)
{
    unsigned int awarded_points;
    if (standing == 0 || finish_position == 0U) return;

    awarded_points = boonta_championship_points_for_position(finish_position);
    standing->points = boonta_unsigned_saturating_add(
        standing->points, awarded_points);
    standing->races_completed = boonta_unsigned_saturating_add(
        standing->races_completed, 1U);
    if (finish_position == 1U) {
        standing->wins = boonta_unsigned_saturating_add(standing->wins, 1U);
    }
    if (finish_position <= 3U) {
        standing->podiums = boonta_unsigned_saturating_add(
            standing->podiums, 1U);
    }
    if (standing->best_finish == 0U ||
        finish_position < standing->best_finish) {
        standing->best_finish = finish_position;
    }
}


/*
 * Compare championship rows for deterministic table ordering.
 * Return -1 when left ranks ahead, 1 when right ranks ahead, 0 for a true tie.
 * Points lead; wins and podiums break ties; then best finish. A zero best
 * finish means the pilot has no classified result and ranks behind any
 * classified best finish. Exact ties remain equal for stable roster ordering.
 */
static inline int boonta_championship_compare_standings(
    const BoontaChampionshipStanding *left,
    const BoontaChampionshipStanding *right)
{
    if (left == 0 || right == 0) return 0;
    if (left->points != right->points) {
        return left->points > right->points ? -1 : 1;
    }
    if (left->wins != right->wins) {
        return left->wins > right->wins ? -1 : 1;
    }
    if (left->podiums != right->podiums) {
        return left->podiums > right->podiums ? -1 : 1;
    }
    if (left->best_finish != right->best_finish) {
        if (left->best_finish == 0U) return 1;
        if (right->best_finish == 0U) return -1;
        return left->best_finish < right->best_finish ? -1 : 1;
    }
    return 0;
}


/*
 * Build a stable, allocation-free order of standing indices for a results
 * table. The returned count is bounded by output_capacity; equal standings
 * retain their original roster order. The caller owns both arrays.
 */
static inline unsigned int boonta_championship_build_stable_order(
    const BoontaChampionshipStanding *standings,
    unsigned int standing_count,
    unsigned int *order,
    unsigned int output_capacity)
{
    unsigned int count = 0U;
    unsigned int i;

    if (standings == 0 || order == 0 || output_capacity == 0U) return 0U;

    /*
     * Maintain only the best output_capacity indices while scanning the full
     * roster. This is a stable top-k insertion: equal rows remain in roster
     * order, and a small output buffer does not hide stronger later entries.
     */
    for (i = 0U; i < standing_count; ++i) {
        unsigned int insertion = count;
        while (insertion > 0U &&
               boonta_championship_compare_standings(
                   &standings[i], &standings[order[insertion - 1U]]) < 0) {
            --insertion;
        }
        if (insertion >= output_capacity) continue;
        if (count < output_capacity) ++count;
        {
            unsigned int shift = count - 1U;
            while (shift > insertion) {
                order[shift] = order[shift - 1U];
                --shift;
            }
        }
        order[insertion] = i;
    }
    return count;
}


#define BOONTA_CHAMPIONSHIP_RACER_COUNT (BOONTA_RIVAL_COUNT + 1U)

/*
 * Fixed-roster event ledger: index 0 is the player and indices 1..N are
 * rivals. A monotonically increasing event_id makes result commits
 * idempotent within an event and rejects stale results from earlier events.
 * Persistence and event-id ownership remain the caller's responsibility.
 */
typedef struct {
    BoontaChampionshipStanding standings[BOONTA_CHAMPIONSHIP_RACER_COUNT];
    unsigned int last_event_id;
    unsigned int recorded_mask;
    unsigned int finish_position_mask;
} BoontaChampionshipState;

static inline void boonta_championship_state_reset(BoontaChampionshipState *state)
{
    unsigned int i;
    if (state == 0) return;
    for (i = 0U; i < BOONTA_CHAMPIONSHIP_RACER_COUNT; ++i) {
        state->standings[i].points = 0U;
        state->standings[i].races_completed = 0U;
        state->standings[i].wins = 0U;
        state->standings[i].podiums = 0U;
        state->standings[i].best_finish = 0U;
    }
    state->last_event_id = 0U;
    state->recorded_mask = 0U;
    state->finish_position_mask = 0U;
}

/*
 * Record one classified finish. Returns 1 only when a new result is committed.
 * Event IDs must be nonzero and increase between championship events.
 * Position zero (DNF/unclassified) and positions outside the four-racer
 * roster are rejected without consuming that racer's one result slot.
 */
static inline int boonta_championship_record_event_result(
    BoontaChampionshipState *state,
    unsigned int event_id,
    unsigned int racer_index,
    unsigned int finish_position)
{
    unsigned int racer_bit;
    unsigned int finish_bit;
    if (state == 0 || event_id == 0U ||
        racer_index >= BOONTA_CHAMPIONSHIP_RACER_COUNT ||
        finish_position == 0U ||
        finish_position > BOONTA_CHAMPIONSHIP_RACER_COUNT) return 0;
    if (event_id < state->last_event_id) return 0;
    if (event_id > state->last_event_id) {
        state->last_event_id = event_id;
        state->recorded_mask = 0U;
        state->finish_position_mask = 0U;
    }
    racer_bit = 1U << racer_index;
    finish_bit = 1U << (finish_position - 1U);
    if ((state->recorded_mask & racer_bit) != 0U ||
        (state->finish_position_mask & finish_bit) != 0U) return 0;
    boonta_championship_record_result(&state->standings[racer_index],
                                      finish_position);
    state->recorded_mask |= racer_bit;
    state->finish_position_mask |= finish_bit;
    return 1;
}


#endif
