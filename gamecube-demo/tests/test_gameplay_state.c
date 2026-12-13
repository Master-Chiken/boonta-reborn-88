#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "../source/gameplay_state.h"
#include "../source/rival_ai.h"
#include "../source/generated_track.h"

static int nearf(float a, float b) { return fabsf(a-b) < 0.00001f; }


static void finite_clamp_tests(void) {
 assert(nearf(boonta_clamp_finite_float(0.04f, -0.085f, 0.085f), 0.04f));
 assert(nearf(boonta_clamp_finite_float(0.12f, -0.085f, 0.085f), 0.085f));
 assert(nearf(boonta_clamp_finite_float(-0.12f, -0.085f, 0.085f), -0.085f));
 assert(nearf(boonta_clamp_finite_float(NAN, -0.085f, 0.085f), 0.0f));
 assert(nearf(boonta_clamp_finite_float(INFINITY, -0.085f, 0.085f), 0.0f));
 assert(nearf(boonta_clamp_finite_float(-INFINITY, -0.085f, 0.085f), 0.0f));
}

static void frame_scale_tests(void) {
 assert(nearf(boonta_frame_scale_from_delta(1.0f / 60.0f), 1.0f));
 assert(nearf(boonta_frame_scale_from_delta(1.0f / 50.0f), 1.2f));
 assert(nearf(boonta_frame_scale_from_delta(1.0f), 3.0f));
 assert(nearf(boonta_frame_scale_from_delta(0.0f), 1.0f));
 assert(nearf(boonta_frame_scale_from_delta(-0.01f), 1.0f));
 assert(nearf(boonta_frame_scale_from_delta(NAN), 1.0f));
 assert(nearf(boonta_frame_scale_from_delta(INFINITY), 3.0f));
}

static void cadence_consistency_tests(void) {
 float speed60 = 0.5f, speed50 = 0.5f;
 float boost60 = 0.8f, boost50 = 0.8f;
 float heat60 = 0.2f, heat50 = 0.2f;
 float lateral60 = 0.05f, lateral50 = 0.05f;
 float distance60 = 0.0f, distance50 = 0.0f;
 float offroad60 = 0.8f, offroad50 = 0.8f;
 float move_velocity60 = 0.01f, move_velocity50 = 0.01f;
 float lateral_position60 = 0.0f, lateral_position50 = 0.0f;
 float rival_z60 = -18.0f, rival_z50 = -18.0f;
 unsigned int i;

 /* One second: accelerate for 0.4 s, coast for 0.4 s, brake for 0.2 s. */
 for (i = 0U; i < 60U; ++i) {
  const int accelerating = i < 24U;
  const int braking = i >= 48U;
  speed60 = boonta_speed_after_input_scaled(speed60, accelerating, braking, 1.0f);
  boost60 = boonta_boost_after_frame_scaled(boost60, 1, 1.0f);
  heat60 = boonta_engine_heat_after_frame_scaled(heat60, 1, 1.0f);
  lateral60 = boonta_lateral_velocity_after_steering_scaled(lateral60, 0.0f, 0.0f, 1.0f);
  distance60 = boonta_distance_after_frame_scaled(distance60, 0.5f, 0, 1.0f);
  offroad60 = boonta_speed_after_offroad_scaled(offroad60, 3.5f, 1.0f);
  move_velocity60 = boonta_lateral_velocity_after_steering_scaled(move_velocity60, 0.2f, 0.5f, 1.0f);
  lateral_position60 = boonta_lateral_position_after_frame(lateral_position60, move_velocity60, 1.0f);
  rival_z60 = boonta_rival_z_after_frame(rival_z60, 0.5f, 1.0f);
 }
 for (i = 0U; i < 50U; ++i) {
  const int accelerating = i < 20U;
  const int braking = i >= 40U;
  speed50 = boonta_speed_after_input_scaled(speed50, accelerating, braking, 1.2f);
  boost50 = boonta_boost_after_frame_scaled(boost50, 1, 1.2f);
  heat50 = boonta_engine_heat_after_frame_scaled(heat50, 1, 1.2f);
  lateral50 = boonta_lateral_velocity_after_steering_scaled(lateral50, 0.0f, 0.0f, 1.2f);
  distance50 = boonta_distance_after_frame_scaled(distance50, 0.5f, 0, 1.2f);
  offroad50 = boonta_speed_after_offroad_scaled(offroad50, 3.5f, 1.2f);
  move_velocity50 = boonta_lateral_velocity_after_steering_scaled(move_velocity50, 0.2f, 0.5f, 1.2f);
  lateral_position50 = boonta_lateral_position_after_frame(lateral_position50, move_velocity50, 1.2f);
  rival_z50 = boonta_rival_z_after_frame(rival_z50, 0.5f, 1.2f);
 }

 assert(nearf(speed60, speed50));
 assert(nearf(boost60, boost50));
 assert(nearf(heat60, heat50));
 assert(nearf(lateral60, lateral50));
 assert(nearf(distance60, distance50));
 assert(nearf(offroad60, offroad50));
 assert(fabsf(rival_z60 - rival_z50) < 0.0001f); /* bounded float accumulation drift */
 assert(fabsf(lateral_position60 - lateral_position50) < 0.005f);
}

static void speed_tests(void) {
 assert(nearf(boonta_speed_after_input(0.0f,1,0),0.012f));
 assert(nearf(boonta_speed_after_input(0.5f,0,0),0.497f));
 assert(nearf(boonta_speed_after_input(0.5f,1,1),0.490f));
 assert(nearf(boonta_speed_after_input(0.0f,0,1),0.0f));
 assert(nearf(boonta_speed_after_input(0.999f,1,0),1.0f));
 /* Extreme inputs must remain inside the normalized speed range. */
 assert(nearf(boonta_speed_after_input(1.0f,1,0),1.0f));
 assert(nearf(boonta_speed_after_input(0.0f,0,1),0.0f));
 assert(nearf(boonta_speed_after_input(-0.5f,0,0),0.0f));
 assert(nearf(boonta_speed_after_input(1.5f,0,0),1.0f));
 /* The unscaled public wrapper must also recover from non-finite state. */
 assert(nearf(boonta_speed_after_input(NAN, 1, 0), 0.012f));
 assert(nearf(boonta_speed_after_input(INFINITY, 0, 0), 0.0f));
 assert(nearf(boonta_speed_after_input(-INFINITY, 1, 0), 0.012f));
 /* The scaled speed helper must recover from invalid state without NaN propagation. */
 assert(nearf(boonta_speed_after_input_scaled(NAN, 1, 0, 1.0f), 0.012f));
 assert(nearf(boonta_speed_after_input_scaled(INFINITY, 0, 0, 1.0f), 0.0f));
 assert(nearf(boonta_speed_after_input_scaled(-INFINITY, 1, 0, 1.0f), 0.012f));
 /* Invalid frame scales must not poison the speed state with NaN/inf. */
 assert(nearf(boonta_speed_after_input_scaled(0.5f, 1, 0, NAN), 0.5f));
 assert(nearf(boonta_speed_after_input_scaled(0.5f, 1, 0, INFINITY), 0.5f));
 assert(nearf(boonta_speed_after_input_scaled(0.5f, 1, 0, -INFINITY), 0.5f));
 assert(nearf(boonta_speed_after_input_scaled(0.5f, 1, 0, -1.0f), 0.5f));
 /* The native loop uses the scaled helper directly; invalid state must not leak. */
 assert(nearf(boonta_speed_after_input_scaled(NAN,1,0,1.0f),0.012f));
 assert(nearf(boonta_speed_after_input_scaled(INFINITY,0,0,1.0f),0.0f));
 assert(nearf(boonta_speed_after_input_scaled(-INFINITY,1,0,1.2f),0.0144f));
}

static void boost_tests(void) {
 assert(boonta_boost_should_activate(1,1,0.50f)==1);
 assert(boonta_boost_should_activate(0,1,0.50f)==0);
 assert(boonta_boost_should_activate(1,0,0.50f)==0);
 assert(boonta_boost_should_activate(1,1,0.01f)==0);
 assert(nearf(boonta_boost_after_frame(0.50f,1),0.4945f));
 assert(nearf(boonta_boost_after_frame(0.50f,0),0.5015f));
 assert(nearf(boonta_boost_after_frame(0.003f,1),0.0f));
 /* Invalid boost resource recovers; invalid time scale contributes no change. */
 assert(nearf(boonta_boost_after_frame_scaled(NAN, 0, 1.0f), 0.0015f));
 assert(nearf(boonta_boost_after_frame_scaled(INFINITY, 1, 1.0f), 0.0f));
 assert(nearf(boonta_boost_after_frame_scaled(0.5f, 1, NAN), 0.5f));
 assert(nearf(boonta_boost_after_frame_scaled(0.5f, 0, -1.0f), 0.5f));
 assert(nearf(boonta_boost_after_frame(0.999f,0),1.0f));
}

static void boost_overheat_tests(void) {
 /* Heat rises under boost, cools when released, and remains clamped. */
 assert(nearf(boonta_engine_heat_after_frame(0.50f, 1), 0.5065f));
 assert(nearf(boonta_engine_heat_after_frame(0.50f, 0), 0.4955f));
 assert(nearf(boonta_engine_heat_after_frame(0.999f, 1), 1.0f));
 assert(nearf(boonta_engine_heat_after_frame(0.003f, 0), 0.0f));
 /* Invalid heat resource recovers; invalid time scale contributes no change. */
 assert(nearf(boonta_engine_heat_after_frame_scaled(NAN, 1, 1.0f), 0.0065f));
 assert(nearf(boonta_engine_heat_after_frame_scaled(INFINITY, 0, 1.0f), 0.0f));
 assert(nearf(boonta_engine_heat_after_frame_scaled(0.5f, 1, NAN), 0.5f));
 assert(nearf(boonta_engine_heat_after_frame_scaled(0.5f, 0, -1.0f), 0.5f));

 /* Boost cannot start above the heat limit or while overheat is latched. */
 assert(boonta_boost_should_activate_with_heat(1, 1, 0.50f, 0.50f, 0));
 assert(!boonta_boost_should_activate_with_heat(1, 1, 0.50f, 0.98f, 0));
 assert(!boonta_boost_should_activate_with_heat(1, 1, 0.50f, 0.30f, 1));
 assert(!boonta_boost_should_activate_with_heat(1, 1, 0.01f, 0.30f, 0));

 /* Enter lockout at 98%, retain it while hot, and re-enable only at 60%. */
 assert(!boonta_boost_overheated_after_frame(0, 0.979f));
 assert(boonta_boost_overheated_after_frame(0, 0.98f));
 assert(boonta_boost_overheated_after_frame(1, 0.85f));
 assert(boonta_boost_overheated_after_frame(1, 0.6001f));
 assert(!boonta_boost_overheated_after_frame(1, 0.60f));

 /* A full cooldown cycle must not pulse boost on/off around the 98% boundary. */
 {
  float heat = 0.97f;
  int overheated = 0;
  int frames = 0;
  while (!overheated && frames < 10) {
   int active = boonta_boost_should_activate_with_heat(1, 1, 1.0f, heat, overheated);
   assert(active);
   heat = boonta_engine_heat_after_frame(heat, active);
   overheated = boonta_boost_overheated_after_frame(overheated, heat);
   ++frames;
  }
  assert(overheated && heat >= 0.98f);
  frames = 0;
  while (overheated && frames < 100) {
   assert(!boonta_boost_should_activate_with_heat(1, 1, 1.0f, heat, overheated));
   heat = boonta_engine_heat_after_frame(heat, 0);
   overheated = boonta_boost_overheated_after_frame(overheated, heat);
   ++frames;
  }
  assert(!overheated && heat <= 0.60f);
  assert(boonta_boost_should_activate_with_heat(1, 1, 1.0f, heat, overheated));
 }
}

static void steering_input_tests(void) {
 /* Ignore analog noise in [-16, 16] and rescale each side to the full range. */
 assert(nearf(boonta_steering_input(0.0f, 0, 0), 0.0f));
 assert(nearf(boonta_steering_input(12.0f, 0, 0), 0.0f));
 assert(nearf(boonta_steering_input(-15.0f, 0, 0), 0.0f));
 /* The deadzone is inclusive; the first value outside it scales continuously. */
 assert(nearf(boonta_steering_input(16.0f, 0, 0), 0.0f));
 assert(nearf(boonta_steering_input(-16.0f, 0, 0), 0.0f));
 assert(nearf(boonta_steering_input(17.0f, 0, 0), 1.0f / 111.0f));
 assert(nearf(boonta_steering_input(-17.0f, 0, 0), -1.0f / 112.0f));
 assert(nearf(boonta_steering_input(71.5f, 0, 0), 0.5f));
 assert(nearf(boonta_steering_input(-72.0f, 0, 0), -0.5f));
 assert(nearf(boonta_steering_input(127.0f, 0, 0), 1.0f));
 assert(nearf(boonta_steering_input(-128.0f, 0, 0), -1.0f));
 /* Non-finite analog input is treated as a neutral stick, not NaN steering. */
 assert(nearf(boonta_steering_input(NAN, 0, 0), 0.0f));
 assert(nearf(boonta_steering_input(INFINITY, 0, 0), 0.0f));
 assert(nearf(boonta_steering_input(-INFINITY, 0, 0), 0.0f));
 assert(nearf(boonta_steering_input(NAN, 1, 0), -0.7f));

 /* D-pad steering adds to analog input, with bounded saturation. */
 assert(nearf(boonta_steering_input(0.0f, 1, 0), -0.7f));
 assert(nearf(boonta_steering_input(0.0f, 0, 1), 0.7f));
 assert(nearf(boonta_steering_input(71.5f, 1, 0), -0.2f));
 assert(nearf(boonta_steering_input(-72.0f, 0, 1), 0.2f));
 assert(nearf(boonta_steering_input(127.0f, 0, 1), 1.0f));
 assert(nearf(boonta_steering_input(-128.0f, 1, 0), -1.0f));

 /* Simultaneous opposite D-pad directions cancel; valid stick input remains. */
 assert(nearf(boonta_steering_input(0.0f, 1, 1), 0.0f));
 assert(nearf(boonta_steering_input(71.5f, 1, 1), 0.5f));
}


static void pitch_tradeoff_tests(void) {
 /* Centered/noisy input is neutral; stick-up maps to nose-down. */
 assert(nearf(boonta_pitch_input(0.0f, 0, 0), 0.0f));
 assert(nearf(boonta_pitch_input(12.0f, 0, 0), 0.0f));
 assert(nearf(boonta_pitch_input(-16.0f, 0, 0), 0.0f));
 assert(nearf(boonta_pitch_input(16.0f, 0, 0), 0.0f));
 assert(nearf(boonta_pitch_input(72.0f, 0, 0), 56.0f / 111.0f));
 assert(nearf(boonta_pitch_input(-72.0f, 0, 0), -0.5f));
 assert(nearf(boonta_pitch_input(127.0f, 0, 0), 1.0f));
 assert(nearf(boonta_pitch_input(-128.0f, 0, 0), -1.0f));
 assert(nearf(boonta_pitch_input(200.0f, 0, 0), 1.0f));
 assert(nearf(boonta_pitch_input(-200.0f, 0, 0), -1.0f));
 assert(nearf(boonta_pitch_input(NAN, 0, 0), 0.0f));
 assert(nearf(boonta_pitch_input(INFINITY, 0, 0), 0.0f));
 assert(nearf(boonta_pitch_input(-INFINITY, 0, 0), 0.0f));

 /* D-pad Up (+0.7f) and Down (-0.7f) pitch controls. */
 assert(nearf(boonta_pitch_input(0.0f, 1, 0), 0.7f));
 assert(nearf(boonta_pitch_input(0.0f, 0, 1), -0.7f));
 assert(nearf(boonta_pitch_input(0.0f, 1, 1), 0.0f));
 assert(nearf(boonta_pitch_input(72.0f, 0, 1), 56.0f / 111.0f - 0.7f));
 assert(nearf(boonta_pitch_input(-72.0f, 1, 0), 0.2f));
 assert(nearf(boonta_pitch_input(127.0f, 1, 0), 1.0f));
 assert(nearf(boonta_pitch_input(-128.0f, 0, 1), -1.0f));
 assert(nearf(boonta_pitch_input(NAN, 1, 0), 0.7f));
 assert(nearf(boonta_pitch_input(INFINITY, 0, 1), -0.7f));

 /* Nose-down trades steering authority for faster progress; nose-up does the opposite. */
 assert(nearf(boonta_steering_after_pitch(0.5f, 0.0f), 0.5f));
 assert(nearf(boonta_steering_after_pitch(0.5f, 1.0f), 0.3f));
 assert(nearf(boonta_steering_after_pitch(0.5f, -1.0f), 0.675f));
 assert(nearf(boonta_steering_after_pitch(1.0f, -1.0f), 1.0f));
 assert(nearf(boonta_steering_after_pitch(0.5f, 2.0f), 0.3f));
 assert(nearf(boonta_steering_after_pitch(0.5f, -2.0f), 0.675f));
 assert(nearf(boonta_steering_after_pitch(NAN, 0.8f), 0.0f));
 assert(nearf(boonta_steering_after_pitch(0.5f, NAN), 0.5f));
 assert(nearf(boonta_steering_after_pitch(INFINITY, 0.5f), 0.0f));
 assert(nearf(boonta_steering_after_pitch(0.5f, INFINITY), 0.5f));

 /* Compare actual forward progress at the same throttle/speed and frame scale. */
 {
  const float neutral = boonta_distance_after_pitch_scaled(0.0f, 0.5f, 0, 0.0f, 1.0f);
  const float nose_down = boonta_distance_after_pitch_scaled(0.0f, 0.5f, 0, 1.0f, 1.0f);
  const float nose_up = boonta_distance_after_pitch_scaled(0.0f, 0.5f, 0, -1.0f, 1.0f);
  assert(nearf(neutral, 0.07f));
  assert(nearf(nose_down, 0.0784f));
  assert(nearf(nose_up, 0.0616f));
  assert(nose_down > neutral && neutral > nose_up);

  /* Pitch is elapsed-time scaled, and boost's greater base motion is preserved. */
  assert(nearf(
      boonta_distance_after_pitch_scaled(0.0f, 0.5f, 1, 1.0f, 1.0f),
      0.1232f));
  assert(nearf(
      boonta_distance_after_pitch_scaled(0.0f, 0.5f, 0, 1.0f, 1.2f),
      0.09408f));
  assert(nearf(
      boonta_distance_after_pitch_scaled(0.0f, 0.5f, 0, NAN, 1.0f),
      0.07f));
  assert(nearf(
      boonta_distance_after_pitch_scaled(10.0f, 0.5f, 0, 1.0f, NAN),
      10.0f));
 }
}



static void track_scroll_tests(void) {
 const float road_length = 2.8f;
 const float wall_length = 10.0f;

 assert(nearf(boonta_track_scroll_offset(0.0f, road_length), 0.0f));
 assert(nearf(boonta_track_scroll_offset(2.7f, road_length), 2.7f));
 assert(nearf(boonta_track_scroll_offset(2.8f, road_length), 0.0f));
 assert(boonta_track_section_index(2.799f, road_length) == 0U);
 assert(boonta_track_section_index(2.8f, road_length) == 1U);
 assert(boonta_track_section_index(9.999f, wall_length) == 0U);
 assert(boonta_track_section_index(10.0f, wall_length) == 1U);

 /* The world-space phase of adjacent segments is continuous at scroll wrap. */
 {
  const float before_distance = 2.799f;
  const float before_scroll = boonta_track_scroll_offset(before_distance, road_length);
  const float before_z = 4.0f + before_scroll - road_length;
  const float before_phase = boonta_track_phase(before_distance, before_z);
  const float after_distance = road_length;
  const float after_z = 4.0f + boonta_track_scroll_offset(after_distance, road_length);
  const float after_phase = boonta_track_phase(after_distance, after_z);
  assert(nearf(before_phase, after_phase));

  const float before_wall_distance = 9.999f;
  const float before_wall_z = -10.0f +
      boonta_track_scroll_offset(before_wall_distance, wall_length) - wall_length;
  const float before_wall_phase = boonta_track_phase(before_wall_distance, before_wall_z);
  const float after_wall_phase = boonta_track_phase(
      wall_length, -10.0f + boonta_track_scroll_offset(wall_length, wall_length));
  assert(nearf(before_wall_phase, after_wall_phase));
 }

 /* Bad distance, segment length or coordinates must not propagate non-finite data. */
 assert(nearf(boonta_track_scroll_offset(-1.0f, road_length), 0.0f));
 assert(nearf(boonta_track_scroll_offset(NAN, road_length), 0.0f));
 assert(nearf(boonta_track_scroll_offset(1.0f, 0.0f), 0.0f));
 assert(boonta_track_section_index(INFINITY, road_length) == 0U);
 assert(boonta_track_section_index(1.0f, NAN) == 0U);
 assert(nearf(boonta_track_phase(NAN, 2.0f), 0.0f));
 assert(nearf(boonta_track_phase(2.0f, INFINITY), 0.0f));
}

static void slide_input_tests(void) {
 /* Digital L or R held triggers slide mode. */
 assert(boonta_slide_input(1, 0, 0, 0) == 1);
 assert(boonta_slide_input(0, 1, 0, 0) == 1);
 assert(boonta_slide_input(1, 1, 0, 0) == 1);

 /* Analog trigger pull >= 40 threshold triggers slide mode. */
 assert(boonta_slide_input(0, 0, 40U, 0) == 1);
 assert(boonta_slide_input(0, 0, 0, 40U) == 1);
 assert(boonta_slide_input(0, 0, 128U, 0) == 1);
 assert(boonta_slide_input(0, 0, 0, 255U) == 1);

 /* Below threshold without digital press remains inactive. */
 assert(boonta_slide_input(0, 0, 0, 0) == 0);
 assert(boonta_slide_input(0, 0, 39U, 0) == 0);
 assert(boonta_slide_input(0, 0, 0, 39U) == 0);
 assert(boonta_slide_input(0, 0, 39U, 39U) == 0);
}

static void slide_drift_tests(void) {
 const float regular_turn = boonta_lateral_velocity_after_steering_scaled(
     0.0f, 1.0f, 1.0f, 1.0f);
 const float slide_turn = boonta_lateral_velocity_after_steering_slide_scaled(
     0.0f, 1.0f, 1.0f, 1, 1.0f);
 const float regular_coast = boonta_lateral_velocity_after_steering_scaled(
     0.05f, 0.0f, 0.0f, 1.0f);
 const float slide_coast = boonta_lateral_velocity_after_steering_slide_scaled(
     0.05f, 0.0f, 0.0f, 1, 1.0f);

 /* Disabled slide preserves established handling; active slide turns harder. */
 assert(nearf(
     boonta_lateral_velocity_after_steering_slide_scaled(
         0.02f, -0.3f, 0.7f, 0, 1.0f),
     boonta_lateral_velocity_after_steering_scaled(
         0.02f, -0.3f, 0.7f, 1.0f)));
 assert(slide_turn > regular_turn);
 assert(slide_coast > regular_coast);
 assert(nearf(slide_coast, 0.04825f));

 /* Drift is still bounded and invalid state/timing remains finite. */
 assert(nearf(
     boonta_lateral_velocity_after_steering_slide_scaled(
         0.2f, 1.0f, 1.0f, 1, 1.0f),
     0.085f));
 assert(nearf(
     boonta_lateral_velocity_after_steering_slide_scaled(
         NAN, NAN, NAN, 1, 1.0f),
     0.0f));
 assert(nearf(
     boonta_lateral_velocity_after_steering_slide_scaled(
         0.05f, 1.0f, 0.5f, 1, NAN),
     0.05f));
}

static void steering_inertia_tests(void) {
 /* Neutral input leaves zero lateral velocity at zero. */
 assert(nearf(boonta_lateral_velocity_after_steering(0.0f, 0.0f, 0.0f), 0.0f));

 /* Steering acceleration grows with speed and is symmetric left/right. */
 assert(nearf(boonta_lateral_velocity_after_steering(0.0f, 1.0f, 0.0f), 0.001656f));
 assert(nearf(boonta_lateral_velocity_after_steering(0.0f, -1.0f, 0.0f), -0.001656f));
 assert(nearf(boonta_lateral_velocity_after_steering(0.0f, 1.0f, 1.0f), 0.004416f));
 assert(nearf(boonta_lateral_velocity_after_steering(0.0f, -1.0f, 1.0f), -0.004416f));

 /* Releasing the stick damps existing drift instead of stopping it instantly. */
 assert(nearf(boonta_lateral_velocity_after_steering(0.05f, 0.0f, 0.0f), 0.046f));
 assert(nearf(boonta_lateral_velocity_after_steering(-0.05f, 0.0f, 0.0f), -0.046f));

 /* The post-damping velocity is clamped even for an abnormal starting state. */
 assert(nearf(boonta_lateral_velocity_after_steering(0.2f, 1.0f, 1.0f), 0.085f));
 assert(nearf(boonta_lateral_velocity_after_steering(-0.2f, -1.0f, 1.0f), -0.085f));
}

static void lap_clock_tests(void) {
 assert(nearf(boonta_elapsed_after_frame(12.0f, 0.5f, 1), 12.5f));
 assert(nearf(boonta_elapsed_after_frame(12.0f, 0.5f, 0), 12.0f));
 assert(nearf(boonta_elapsed_after_frame(12.0f, 0.0f, 1), 12.0f));
 assert(nearf(boonta_elapsed_after_frame(12.0f, -0.1f, 1), 12.0f));
 assert(nearf(boonta_elapsed_after_frame(12.0f, NAN, 1), 12.0f));
 assert(nearf(boonta_elapsed_after_frame(NAN, 0.1f, 1), 0.1f));
 assert(nearf(boonta_elapsed_after_frame(12.0f, 2.0f, 1), 13.0f));

 assert(nearf(boonta_best_lap_after_finish(0.0f, 21.5f), 21.5f));
 assert(nearf(boonta_best_lap_after_finish(21.5f, 22.0f), 21.5f));
 assert(nearf(boonta_best_lap_after_finish(21.5f, 18.25f), 18.25f));
 assert(nearf(boonta_best_lap_after_finish(21.5f, 0.0f), 21.5f));
 assert(nearf(boonta_best_lap_after_finish(21.5f, NAN), 21.5f));
}

static void lap_tests(void) {
 assert(boonta_lap_was_crossed(0.0f,119.99f,120.0f)==0);
 assert(boonta_lap_was_crossed(119.99f,120.01f,120.0f)==1);
 assert(boonta_lap_was_crossed(120.0f,120.1f,120.0f)==0);
 assert(boonta_lap_was_crossed(239.99f,240.01f,120.0f)==1);
 assert(boonta_lap_was_crossed(10.0f,9.0f,120.0f)==0);
 assert(boonta_lap_was_crossed(10.0f,20.0f,0.0f)==0);
 assert(boonta_lap_was_crossed(10.0f,20.0f,-120.0f)==0);
 assert(boonta_lap_was_crossed(-1.0f,120.0f,120.0f)==0);
 /* Reject non-finite values before any float-to-integer conversion. */
 assert(boonta_lap_was_crossed(NAN,120.0f,120.0f)==0);
 assert(boonta_lap_was_crossed(0.0f,NAN,120.0f)==0);
 assert(boonta_lap_was_crossed(0.0f,120.0f,INFINITY)==0);
 assert(boonta_lap_was_crossed(INFINITY,INFINITY,120.0f)==0);
 /* A finite but enormous distance must not overflow an unsigned lap index. */
 assert(boonta_lap_was_crossed(0.0f,3.0e38f,120.0f)==1);
 /* Finite inputs can still overflow the floating-point division itself. */
 assert(boonta_lap_was_crossed(1.0e30f,2.0e30f,1.0e-10f)==1);
 assert(boonta_lap_was_crossed(2.0e30f,2.0e30f,1.0e-10f)==0);
 /* Exact boundary crossings count once; a stationary frame never counts. */
 assert(boonta_lap_was_crossed(119.0f,120.0f,120.0f)==1);
 assert(boonta_lap_was_crossed(120.0f,120.0f,120.0f)==0);
}

static void three_lap_finish_tests(void) {
 unsigned int laps = 0U;
 laps = boonta_lap_count_after_frame(laps, 0.0f, 119.99f, 120.0f);
 assert(laps == 0U);
 assert(!boonta_race_is_finished(laps, 3U));

 laps = boonta_lap_count_after_frame(laps, 119.99f, 120.01f, 120.0f);
 assert(laps == 1U);
 assert(!boonta_race_is_finished(laps, 3U));

 laps = boonta_lap_count_after_frame(laps, 239.99f, 240.01f, 120.0f);
 assert(laps == 2U);
 assert(!boonta_race_is_finished(laps, 3U));

 laps = boonta_lap_count_after_frame(laps, 359.99f, 360.01f, 120.0f);
 assert(laps == 3U);
 assert(boonta_race_is_finished(laps, 3U));
 assert(boonta_race_is_finished(4U, 3U));
 assert(!boonta_race_is_finished(3U, 0U));

 /* No new lap should be counted after movement stops at the finish. */
 laps = boonta_lap_count_after_frame(laps, 360.01f, 360.01f, 120.0f);
 assert(laps == 3U);

 /* A large distance correction must count every crossed lap, not only one. */
 assert(boonta_lap_count_after_frame(0U, 10.0f, 370.0f, 120.0f) == 3U);
 assert(boonta_lap_count_after_frame(2U, 119.0f, 361.0f, 120.0f) == 5U);
 /* Invalid or backwards movement never creates lap progress. */
 assert(boonta_lap_count_after_frame(2U, 121.0f, 119.0f, 120.0f) == 2U);
 assert(boonta_lap_count_after_frame(2U, 0.0f, INFINITY, 120.0f) == 2U);

 /* Lap count saturates instead of wrapping at UINT_MAX. */
 assert(boonta_lap_count_after_frame(0xffffffffU, 119.0f, 121.0f, 120.0f) == 0xffffffffU);
 /* Multi-boundary increments must saturate, never wrap the unsigned counter. */
 assert(boonta_lap_count_after_frame(0xfffffffeU, 0.0f, 360.0f, 120.0f) == 0xffffffffU);
 /* A boundary reached exactly counts once; remaining on it does not count again. */
 assert(boonta_lap_count_after_frame(0U, 119.0f, 120.0f, 120.0f) == 1U);
 assert(boonta_lap_count_after_frame(1U, 120.0f, 120.0f, 120.0f) == 1U);
 /* Invalid lap lengths and negative distances must leave progress unchanged. */
 assert(boonta_lap_count_after_frame(2U, 0.0f, 240.0f, 0.0f) == 2U);
 assert(boonta_lap_count_after_frame(2U, 0.0f, 240.0f, NAN) == 2U);
 assert(boonta_lap_count_after_frame(2U, -1.0f, 240.0f, 120.0f) == 2U);
}


static void multiple_rival_spacing_tests(void) {
 assert(BOONTA_RIVAL_COUNT == 3U);
 assert(nearf(boonta_rival_initial_z(0U), -18.0f));
 assert(nearf(boonta_rival_initial_z(1U), -34.0f));
 assert(nearf(boonta_rival_initial_z(2U), -50.0f));

 /* Rivals start at stable absolute route-distance offsets. */
 assert(nearf(boonta_rival_initial_progress(0U), 22.0f));
 assert(nearf(boonta_rival_initial_progress(1U), 38.0f));
 assert(nearf(boonta_rival_initial_progress(2U), 54.0f));

 assert(boonta_rival_event(boonta_rival_initial_z(0U), 0.0f, 0.0f) == BOONTA_RIVAL_EVENT_NONE);
 assert(boonta_rival_event(boonta_rival_initial_z(1U), 0.0f, 0.0f) == BOONTA_RIVAL_EVENT_NONE);
 assert(boonta_rival_event(boonta_rival_initial_z(2U), 0.0f, 0.0f) == BOONTA_RIVAL_EVENT_NONE);
}

static void rival_absolute_progress_tests(void) {
 float progress = boonta_rival_initial_progress(0U);
 float relative_z = boonta_rival_relative_z_from_progress(0.0f, progress);
 float next_progress;
 float next_z;

 assert(nearf(relative_z, -18.0f));
 next_progress = boonta_rival_progress_after_frame(progress, 0.5f, 1.0f);
 assert(nearf(next_progress, 22.07f));
 assert(next_progress > progress);

 /* Passing a rival leaves it behind at its own world position. */
 next_z = boonta_rival_relative_z_from_progress(25.0f, next_progress);
 assert(nearf(next_z, 6.93f));
 assert(boonta_rival_event_after_frame(relative_z, next_z, 0.0f, 0.0f) ==
        BOONTA_RIVAL_EVENT_OVERTAKE);

 progress = next_progress;
 next_progress = boonta_rival_progress_after_frame(progress, 0.5f, 1.0f);
 next_z = boonta_rival_relative_z_from_progress(26.0f, next_progress);
 assert(nearf(next_progress, 22.14f));
 assert(boonta_rival_event_after_frame(6.93f, next_z, 0.0f, 0.0f) ==
        BOONTA_RIVAL_EVENT_NONE);

 assert(nearf(boonta_rival_progress_after_frame(10.0f, 0.5f, NAN), 10.0f));
 assert(nearf(boonta_rival_progress_after_frame(NAN, 0.5f, 1.0f), 0.07f));
 assert(nearf(boonta_rival_relative_z_from_progress(NAN, 10.0f), 0.0f));
}

static void rival_contact_velocity_tests(void) {
 /* A collision impulse stays inside the same +/-0.085 steering-velocity bound. */
 assert(nearf(boonta_lateral_velocity_after_rival_contact(0.05f, 0.0f, 0.0f),
              0.015f));
 assert(nearf(boonta_lateral_velocity_after_rival_contact(0.08f, 0.5f, 0.0f),
              0.085f));
 assert(nearf(boonta_lateral_velocity_after_rival_contact(-0.08f, -0.5f, 0.0f),
              -0.085f));

 /* Invalid velocity is reset before the collision impulse is applied. */
 assert(nearf(boonta_lateral_velocity_after_rival_contact(NAN, 0.0f, 1.0f),
              -0.035f));
 assert(nearf(boonta_lateral_velocity_after_rival_contact(INFINITY, 0.0f, 1.0f),
              -0.035f));
 assert(nearf(boonta_lateral_velocity_after_rival_contact(-INFINITY, 0.0f, -1.0f),
              0.035f));

 /* Invalid lateral positions suppress direction guessing but preserve safe velocity. */
 assert(nearf(boonta_lateral_velocity_after_rival_contact(0.04f, NAN, 0.0f), 0.04f));
 assert(nearf(boonta_lateral_velocity_after_rival_contact(0.04f, 0.0f, INFINITY), 0.04f));
 assert(nearf(boonta_lateral_velocity_after_rival_contact(0.12f, 0.0f, NAN), 0.085f));
}

static void multiframe_rival_contact_tests(void) {
 float speed = 0.90f;
 float player_lateral = 0.0f;
 float lateral_velocity = 0.0f;
 const float rival_laterals[] = { 0.50f, -0.50f, 0.20f, -0.20f };
 unsigned int i;

 /*
  * Several contacts across a race should reduce speed without producing
  * non-finite state or allowing lateral momentum to escape its physics bound.
  * The neutral-steering frame between contacts models the retained drift.
  */
 for (i = 0U; i < sizeof(rival_laterals) / sizeof(rival_laterals[0]); ++i) {
  const float speed_before = speed;

  speed = boonta_speed_after_rival_contact(speed);
  lateral_velocity = boonta_lateral_velocity_after_rival_contact(
      lateral_velocity, player_lateral, rival_laterals[i]);
  player_lateral = boonta_lateral_position_after_frame(
      player_lateral, lateral_velocity, 1.0f);
  lateral_velocity = boonta_lateral_velocity_after_steering_scaled(
      lateral_velocity, 0.0f, speed, 1.0f);

  assert(isfinite(speed) && speed >= 0.0f && speed <= 1.0f);
  assert(isfinite(player_lateral));
  assert(isfinite(lateral_velocity));
  assert(fabsf(lateral_velocity) <= 0.085f);
  assert(speed < speed_before);
 }

 /* Four successive contacts must clamp the racer at rest, never below zero. */
 assert(nearf(speed, 0.0f));
}

static void rival_event_tests(void) {
 /* The rival only triggers a contact/overtake decision once it reaches the player. */
 assert(boonta_rival_event(-18.0f, 0.0f, 0.0f) == BOONTA_RIVAL_EVENT_NONE);
 assert(boonta_rival_event(-1.0f, 0.0f, 0.0f) == BOONTA_RIVAL_EVENT_NONE);
 assert(boonta_rival_event(-0.99f, 0.0f, 0.0f) == BOONTA_RIVAL_EVENT_COLLISION);
 assert(boonta_rival_event(1.79f, 0.0f, 2.0f) == BOONTA_RIVAL_EVENT_OVERTAKE);
 assert(boonta_rival_event(1.8f, 0.0f, 0.0f) == BOONTA_RIVAL_EVENT_OVERTAKE);
 assert(boonta_rival_event(2.1f, 0.0f, 0.0f) == BOONTA_RIVAL_EVENT_OVERTAKE);

 /* The 0.92 lane-gap boundary is not a collision; it counts as an overtake. */
 assert(boonta_rival_event(0.0f, 0.92f, 0.0f) == BOONTA_RIVAL_EVENT_OVERTAKE);
 assert(boonta_rival_event(0.0f, 0.919f, 0.0f) == BOONTA_RIVAL_EVENT_COLLISION);

  /* Transition events fire once on entry/crossing, not on every overlap frame. */
  assert(boonta_rival_event_after_frame(-1.01f, -0.99f, 0.0f, 0.0f) == BOONTA_RIVAL_EVENT_COLLISION);
  assert(boonta_rival_event_after_frame(-0.99f, -0.95f, 0.0f, 0.0f) == BOONTA_RIVAL_EVENT_NONE);
  assert(boonta_rival_event_after_frame(1.79f, 1.80f, 0.0f, 2.0f) == BOONTA_RIVAL_EVENT_OVERTAKE);
  assert(boonta_rival_event_after_frame(1.80f, 1.90f, 0.0f, 2.0f) == BOONTA_RIVAL_EVENT_NONE);
  assert(boonta_rival_event_after_frame(2.0f, 1.7f, 0.1f, 0.2f) == BOONTA_RIVAL_EVENT_COLLISION);
 /* Contact penalty is bounded and the lateral response pushes away from the rival. */
 assert(nearf(boonta_speed_after_rival_contact(1.0f), 0.72f));
 assert(nearf(boonta_speed_after_rival_contact(0.1f), 0.0f));
 assert(nearf(boonta_speed_after_rival_contact(0.0f), 0.0f));
 assert(nearf(boonta_rival_contact_nudge(-0.5f, 0.0f), -0.035f));
 assert(nearf(boonta_rival_contact_nudge(0.5f, 0.0f), 0.035f));
 assert(nearf(boonta_rival_contact_nudge(0.0f, 0.0f), -0.035f));
}

static void overtake_count_tests(void) {
 assert(boonta_overtake_count_after_event(0U) == 1U);
 assert(boonta_overtake_count_after_event(10U) == 11U);
 assert(boonta_overtake_count_after_event(0xfffffffeU) == 0xffffffffU);
 assert(boonta_overtake_count_after_event(0xffffffffU) == 0xffffffffU);
}


static void road_width_alignment_tests(void) {
 /* The renderer's effective width stays within its documented runtime bounds. */
 assert(nearf(boonta_effective_road_half_width(3.4f), 3.4f));
 assert(nearf(boonta_effective_road_half_width(3.6f), BOONTA_REFERENCE_ROAD_HALF_WIDTH));
 assert(nearf(boonta_effective_road_half_width(0.5f), BOONTA_MIN_ROAD_HALF_WIDTH));
 assert(nearf(boonta_effective_road_half_width(100.0f), BOONTA_MAX_ROAD_HALF_WIDTH));
 assert(nearf(boonta_effective_road_half_width(NAN), BOONTA_REFERENCE_ROAD_HALF_WIDTH));
 assert(nearf(boonta_effective_road_half_width(INFINITY), BOONTA_REFERENCE_ROAD_HALF_WIDTH));

 /* Road edges map to the same reference coordinate for narrow and broad tracks. */
 assert(nearf(boonta_normalize_road_lateral(2.2f, 0.5f), 3.6f));
 assert(nearf(boonta_normalize_road_lateral(4.8f, 100.0f), 3.6f));
 assert(nearf(boonta_normalize_road_lateral(-2.2f, 0.5f), -3.6f));
 assert(nearf(boonta_normalize_road_lateral(-4.8f, 100.0f), -3.6f));
 assert(nearf(boonta_restore_road_lateral(3.6f, 0.5f), 2.2f));
 assert(nearf(boonta_restore_road_lateral(-3.6f, 100.0f), -4.8f));

 /* Rail recovery restores the width-aware visible rail line. */
 {
  const float narrow_limit = boonta_normalized_rail_limit(0.5f);
  const float broad_limit = boonta_normalized_rail_limit(100.0f);
  const float narrow_rail = boonta_restore_road_lateral(narrow_limit, 0.5f);
  const float broad_rail = boonta_restore_road_lateral(broad_limit, 100.0f);
  assert(nearf(narrow_rail, 2.2f + BOONTA_RAIL_OUTER_OFFSET));
  assert(nearf(broad_rail, 4.8f + BOONTA_RAIL_OUTER_OFFSET));
  assert(nearf(boonta_restore_road_lateral(
      boonta_lateral_after_rail_contact(narrow_limit + 1.0f, 0.5f), 0.5f),
      narrow_rail));
  assert(nearf(boonta_restore_road_lateral(
      boonta_lateral_after_rail_contact(broad_limit + 1.0f, 100.0f), 100.0f),
      broad_rail));
 }

 assert(nearf(boonta_normalize_road_lateral(NAN, 3.6f), 0.0f));
 assert(nearf(boonta_restore_road_lateral(INFINITY, 3.6f), 0.0f));
}

static void offroad_and_rail_tests(void) {
 /* No speed loss on the road, including its exact 3.6-unit edge. */
 assert(nearf(boonta_speed_after_offroad(0.5f, 0.0f), 0.5f));
 assert(nearf(boonta_speed_after_offroad(0.5f, 3.6f), 0.5f));
 assert(nearf(boonta_speed_after_offroad(0.5f, -3.6f), 0.5f));

 /* Off-road drag starts strictly outside the rendered road edge and is symmetric. */
 assert(nearf(boonta_speed_after_offroad(0.5f, 3.61f), 0.49188f));
 assert(nearf(boonta_speed_after_offroad(0.5f, -3.61f), 0.49188f));
 assert(nearf(boonta_speed_after_offroad(0.01f, 3.85f), 0.0f));
 assert(nearf(boonta_speed_after_offroad(1.0f, 100.0f), 0.0f));

 /* A rail contact triggers strictly beyond the width-aware outer line. */
 {
  const float rail_limit = boonta_normalized_rail_limit(
      BOONTA_REFERENCE_ROAD_HALF_WIDTH);
  assert(!boonta_is_past_rail(rail_limit, BOONTA_REFERENCE_ROAD_HALF_WIDTH));
  assert(!boonta_is_past_rail(-rail_limit, BOONTA_REFERENCE_ROAD_HALF_WIDTH));
  assert(boonta_is_past_rail(rail_limit + 0.001f,
                             BOONTA_REFERENCE_ROAD_HALF_WIDTH));
  assert(boonta_is_past_rail(-rail_limit - 0.001f,
                             BOONTA_REFERENCE_ROAD_HALF_WIDTH));
  assert(nearf(boonta_lateral_after_rail_contact(
      rail_limit + 1.0f, BOONTA_REFERENCE_ROAD_HALF_WIDTH), rail_limit));
  assert(nearf(boonta_lateral_after_rail_contact(
      -rail_limit - 1.0f, BOONTA_REFERENCE_ROAD_HALF_WIDTH), -rail_limit));
  assert(nearf(boonta_lateral_after_rail_contact(
      3.0f, BOONTA_REFERENCE_ROAD_HALF_WIDTH), 3.0f));
 }

 /* The contact reverses and attenuates lateral velocity (bounce-back). */
 assert(nearf(boonta_lateral_velocity_after_rail_contact(0.08f), -0.028f));
 assert(nearf(boonta_lateral_velocity_after_rail_contact(-0.08f), 0.028f));
}

static void distance_progression_tests(void) {
 assert(nearf(boonta_distance_after_frame(0.0f, 0.5f, 0), 0.07f));
 assert(nearf(boonta_distance_after_frame(0.0f, 0.5f, 1), 0.11f));
 assert(nearf(boonta_distance_after_frame(10.0f, 1.0f, 0), 10.14f));
 assert(nearf(boonta_distance_after_frame(10.0f, 1.0f, 1), 10.22f));
}

/* Deterministic straight-line frame simulation: exercises the same speed,
 * boost, distance and lap helpers called by the native GameCube loop.
 * This is a host regression test, not proof of live controller or hardware input. */
static void simulated_three_lap_run_tests(void) {
 float distance = 0.0f;
 float speed = 0.0f;
 float boost = 1.0f;
 float heat = 0.0f;
 float race_seconds = 0.0f;
 float lap_seconds = 0.0f;
 float best_lap_seconds = 0.0f;
 float last_lap_seconds = 0.0f;
 unsigned int laps = 0U;
 unsigned int frames = 0U;
 int overheated = 0;
 int finished = 0;

 while (!finished && frames < 5000U) {
  const int boost_active = boonta_boost_should_activate_with_heat(1, 1, boost, heat, overheated);
  const float previous_distance = distance;
  const unsigned int previous_laps = laps;
  race_seconds = boonta_elapsed_after_frame(race_seconds, 1.0f / 60.0f, 1);
  lap_seconds = boonta_elapsed_after_frame(lap_seconds, 1.0f / 60.0f, 1);
  boost = boonta_boost_after_frame(boost, boost_active);
  heat = boonta_engine_heat_after_frame(heat, boost_active);
  overheated = boonta_boost_overheated_after_frame(overheated, heat);
  speed = boonta_speed_after_input(speed, 1, 0);
  distance = boonta_distance_after_frame(distance, speed, boost_active);
  laps = boonta_lap_count_after_frame(laps, previous_distance, distance, 120.0f);
  if (laps > previous_laps) {
   last_lap_seconds = lap_seconds;
   best_lap_seconds = boonta_best_lap_after_finish(best_lap_seconds, last_lap_seconds);
   lap_seconds = 0.0f;
  }
  finished = boonta_race_is_finished(laps, 3U);
  if (finished) {
   speed = 0.0f;
   lap_seconds = last_lap_seconds;
  }
  ++frames;
 }

 assert(frames > 0U && frames < 5000U);
 assert(finished == 1);
 assert(laps == 3U);
 assert(distance >= 360.0f);
 assert(race_seconds > 0.0f);
 assert(best_lap_seconds > 0.0f);
 assert(last_lap_seconds > 0.0f);
 assert(nearf(lap_seconds, last_lap_seconds));
 assert(nearf(speed, 0.0f));
}

static void non_finite_physics_state_tests(void) {
 /* Steering inputs and residual state must recover without propagating NaN. */
 assert(nearf(boonta_lateral_velocity_after_steering_scaled(NAN, 1.0f, 0.5f, 1.0f),
              boonta_lateral_velocity_after_steering_scaled(0.0f, 1.0f, 0.5f, 1.0f)));
 assert(nearf(boonta_lateral_velocity_after_steering_scaled(0.0f, NAN, 0.5f, 1.0f),
              boonta_lateral_velocity_after_steering_scaled(0.0f, 0.0f, 0.5f, 1.0f)));
 assert(nearf(boonta_lateral_velocity_after_steering_scaled(0.0f, 1.0f, INFINITY, 1.0f),
              boonta_lateral_velocity_after_steering_scaled(0.0f, 1.0f, 0.0f, 1.0f)));
 assert(nearf(boonta_lateral_position_after_frame(NAN, 0.04f, 1.0f), 0.04f));
 assert(nearf(boonta_lateral_position_after_frame(1.0f, NAN, 1.0f), 1.0f));
 assert(nearf(boonta_lateral_position_after_frame(INFINITY, 0.04f, 1.0f), 0.04f));

 /* Distance and rival movement recover from corrupt inputs deterministically. */
 assert(nearf(boonta_distance_after_frame_scaled(NAN, 0.5f, 0, 1.0f), 0.07f));
 assert(nearf(boonta_distance_after_frame_scaled(10.0f, NAN, 0, 1.0f), 10.0f));
 assert(nearf(boonta_distance_after_frame_scaled(INFINITY, 0.5f, 0, 1.0f), 0.07f));
 assert(nearf(boonta_rival_z_after_frame(NAN, 0.5f, 1.0f),
              boonta_rival_z_after_frame(-18.0f, 0.5f, 1.0f)));
 assert(nearf(boonta_rival_z_after_frame(-18.0f, NAN, 1.0f),
              boonta_rival_z_after_frame(-18.0f, 0.0f, 1.0f)));
 assert(boonta_rival_event(NAN, 0.0f, 0.0f) == BOONTA_RIVAL_EVENT_NONE);

  assert(boonta_rival_event_after_frame(NAN, 0.0f, 0.0f, 0.0f) == BOONTA_RIVAL_EVENT_NONE); assert(boonta_rival_event(0.0f, NAN, 0.0f) == BOONTA_RIVAL_EVENT_NONE);
 assert(boonta_rival_event(0.0f, 0.0f, INFINITY) == BOONTA_RIVAL_EVENT_NONE);
 assert(nearf(boonta_speed_after_rival_contact(NAN), 0.0f));
 assert(nearf(boonta_speed_after_rival_contact(INFINITY), 0.0f));
 assert(nearf(boonta_rival_contact_nudge(NAN, 0.0f), 0.0f));

 /* Off-road and rail helpers must not feed invalid values back into the loop. */
 assert(nearf(boonta_speed_after_offroad_scaled(NAN, 0.0f, 1.0f), 0.0f));
 assert(nearf(boonta_speed_after_offroad_scaled(0.5f, NAN, 1.0f), 0.5f));
 assert(nearf(boonta_abs_float(NAN), 0.0f));
 assert(!boonta_is_past_rail(NAN, BOONTA_REFERENCE_ROAD_HALF_WIDTH));
 assert(nearf(boonta_lateral_after_rail_contact(NAN, BOONTA_REFERENCE_ROAD_HALF_WIDTH), 0.0f));
 assert(nearf(boonta_lateral_after_rail_contact(INFINITY, BOONTA_REFERENCE_ROAD_HALF_WIDTH), 0.0f));
 assert(nearf(boonta_lateral_velocity_after_rail_contact(NAN), 0.0f));
 assert(nearf(boonta_lateral_velocity_after_rail_contact(INFINITY), 0.0f));

 /* A corrupted boost/heat value must not briefly enable boost for one frame. */
 assert(!boonta_boost_should_activate(1, 1, INFINITY));
 assert(!boonta_boost_should_activate_with_heat(1, 1, 0.5f, NAN, 0));
}

static void race_session_transition_tests(void) {
 BoontaRaceState state = {0};
 float frozen_race_seconds;
 float frozen_lap_seconds;

 boonta_race_state_reset(&state);
 assert(state.session_phase == BOONTA_RACE_SESSION_READY);
 assert(!boonta_race_session_should_advance(&state));

 /* A completed lap counter cannot finish a READY or PAUSED session. */
 state.lap_count = 3U;
 boonta_race_session_finish_if_complete(&state, 3U);
 assert(state.session_phase == BOONTA_RACE_SESSION_READY);
 boonta_race_session_finish_if_complete(&state, 0U);
 assert(state.session_phase == BOONTA_RACE_SESSION_READY);
 state.session_phase = BOONTA_RACE_SESSION_PAUSED;
 boonta_race_session_finish_if_complete(&state, 3U);
 assert(state.session_phase == BOONTA_RACE_SESSION_PAUSED);
 boonta_race_state_reset(&state);

 boonta_race_session_start_press(&state);
 assert(state.session_phase == BOONTA_RACE_SESSION_ACTIVE);
 assert(boonta_race_session_should_advance(&state));
 state.race_seconds = boonta_elapsed_after_frame(state.race_seconds, 0.5f,
     boonta_race_session_should_advance(&state));
 state.lap_seconds = boonta_elapsed_after_frame(state.lap_seconds, 0.5f,
     boonta_race_session_should_advance(&state));
 assert(nearf(state.race_seconds, 0.5f));
 assert(nearf(state.lap_seconds, 0.5f));

 boonta_race_session_start_press(&state);
 assert(state.session_phase == BOONTA_RACE_SESSION_PAUSED);
 assert(!boonta_race_session_should_advance(&state));
 frozen_race_seconds = state.race_seconds;
 frozen_lap_seconds = state.lap_seconds;
 state.race_seconds = boonta_elapsed_after_frame(state.race_seconds, 1.0f,
     boonta_race_session_should_advance(&state));
 state.lap_seconds = boonta_elapsed_after_frame(state.lap_seconds, 1.0f,
     boonta_race_session_should_advance(&state));
 assert(nearf(state.race_seconds, frozen_race_seconds));
 assert(nearf(state.lap_seconds, frozen_lap_seconds));
 boonta_race_session_start_press(&state);
 assert(state.session_phase == BOONTA_RACE_SESSION_ACTIVE);

 state.speed = 0.8f;
 state.boost_active = 1;
 state.slide_active = 1;
 state.race_seconds = 68.75f;
 state.overtake_count = 4U;
 {
  const float completed_lap_seconds[3] = {23.5f, 21.25f, 22.5f};
  unsigned int lap;
  for (lap = 1U; lap <= 3U; ++lap) {
   const float previous_distance = state.distance;
   const unsigned int previous_laps = state.lap_count;
   state.lap_seconds = completed_lap_seconds[lap - 1U];
   state.distance = (float)lap * 120.0f + 0.01f;
   state.lap_count = boonta_lap_count_after_frame(
       state.lap_count, previous_distance, state.distance, 120.0f);
   if (state.lap_count > previous_laps) {
    state.last_lap_seconds = state.lap_seconds;
    if (lap == 1U) {
     assert(!boonta_race_record_lap_time(&state, NAN));
     assert(!boonta_race_record_lap_time(&state, INFINITY));
     assert(!boonta_race_record_lap_time(&state, 0.0f));
    }
    assert(boonta_race_record_lap_time(&state, state.last_lap_seconds));
    assert(!boonta_race_record_lap_time(&state, state.last_lap_seconds + 1.0f));
    state.best_lap_seconds = boonta_best_lap_after_finish(
        state.best_lap_seconds, state.last_lap_seconds);
    state.lap_seconds = 0.0f;
   }
   boonta_race_session_finish_if_complete(&state, 3U);
   if (lap < 3U) {
    assert(state.session_phase == BOONTA_RACE_SESSION_ACTIVE);
    assert(boonta_race_session_should_advance(&state));
   }
  }
 }
 assert(state.lap_count == 3U);
 assert(state.lap_times_recorded_mask == 0x7U);
 assert(nearf(state.lap_times[0], 23.5f));
 assert(nearf(state.lap_times[1], 21.25f));
 assert(nearf(state.lap_times[2], 22.5f));
 assert(state.session_phase == BOONTA_RACE_SESSION_RESULTS);
 assert(!boonta_race_session_should_advance(&state));
 assert(nearf(state.speed, 0.0f));
 assert(state.boost_active == 0);
 assert(state.slide_active == 0);
 assert(nearf(state.lap_seconds, state.last_lap_seconds));

 frozen_race_seconds = state.race_seconds;
 frozen_lap_seconds = state.lap_seconds;
 boonta_race_session_start_press(&state);
 boonta_race_session_finish_if_complete(&state, 3U);
 state.race_seconds = boonta_elapsed_after_frame(state.race_seconds, 1.0f,
     boonta_race_session_should_advance(&state));
 state.lap_seconds = boonta_elapsed_after_frame(state.lap_seconds, 1.0f,
     boonta_race_session_should_advance(&state));
 assert(state.session_phase == BOONTA_RACE_SESSION_RESULTS);
 assert(nearf(state.race_seconds, frozen_race_seconds));
 assert(nearf(state.lap_seconds, frozen_lap_seconds));
 assert(state.lap_count == 3U);
 assert(nearf(state.last_lap_seconds, 22.5f));
 assert(nearf(state.best_lap_seconds, 21.25f));
 assert(state.overtake_count == 4U);
 assert(!boonta_race_record_lap_time(&state, 10.0f));

 boonta_race_state_reset(&state);
 assert(state.session_phase == BOONTA_RACE_SESSION_READY);
 assert(state.lap_count == 0U);
 assert(state.lap_times_recorded_mask == 0U);
 assert(nearf(state.lap_times[0], 0.0f));
 assert(nearf(state.lap_times[1], 0.0f));
 assert(nearf(state.lap_times[2], 0.0f));
 assert(nearf(state.distance, 0.0f));
 assert(nearf(state.route_progress, 0.0f));
 boonta_race_session_start_press(&state);
 assert(state.session_phase == BOONTA_RACE_SESSION_ACTIVE);
 assert(boonta_race_session_should_advance(&state));

 state.session_phase = (BoontaRaceSessionPhase)99;
 boonta_race_session_start_press(&state);
 assert(state.session_phase == BOONTA_RACE_SESSION_READY);
 assert(!boonta_race_session_should_advance(&state));

 boonta_race_session_start_press(NULL);
 boonta_race_session_finish_if_complete(NULL, 3U);
 assert(!boonta_race_session_should_advance(NULL));
}

static void normalized_route_progress_is_independent_of_physical_distance(void)
{
    BoontaRaceState state = {0};
    float route_progress = 0.0f;

    assert(boonta_rival_progress_from_cursor_state(
        1U, 0.25f, 184.0f, &route_progress));
    assert(nearf(route_progress, 230.0f));
    assert(route_progress != 205.0f);

    boonta_race_state_reset(&state);
    state.distance = 205.0f;
    state.route_progress = route_progress;
    state.rival_progress[0] = 220.0f;
    state.rival_progress[1] = 225.0f;
    state.rival_progress[2] = 180.0f;

    /* The player is physically at 205 m, but race progress is 230 m. */
    assert(boonta_race_current_position(&state) == 1U);

    /* Reset clears both coordinates; the old physical distance never leaks into ranking. */
    boonta_race_state_reset(&state);
    assert(nearf(state.distance, 0.0f));
    assert(nearf(state.route_progress, 0.0f));
}

static void race_order_and_finish_tests(void) {
 BoontaRaceState state = {0};

 boonta_race_state_reset(&state);
 boonta_race_session_start_press(&state);
 state.distance = 500.0f; /* Physical distance may differ after taking a longer branch. */
 state.route_progress = 75.0f; /* Race coordinate is normalized to the authored lap progress. */
 state.rival_progress[0] = 90.0f;
 state.rival_progress[1] = 70.0f;
 state.rival_progress[2] = 80.0f;
 assert(boonta_race_current_position(&state) == 3U);
 assert(nearf(boonta_rival_finish_progress(22.0f, 100.0f, 3U), 322.0f));
 assert(nearf(boonta_rival_finish_progress(38.0f, 100.0f, 3U), 338.0f));
 assert(nearf(boonta_rival_finish_progress(54.0f, 100.0f, 3U), 354.0f));
 /* A branched cursor may produce a non-integer normalized grid progress. */
 assert(nearf(boonta_rival_finish_progress(37.25f, 100.0f, 3U), 337.25f));
 assert(nearf(boonta_rival_finish_progress(NAN, 100.0f, 3U), 0.0f));
 assert(nearf(boonta_rival_finish_progress(-1.0f, 100.0f, 3U), 0.0f));
 assert(nearf(boonta_rival_finish_progress(22.0f, NAN, 3U), 0.0f));
 assert(nearf(boonta_rival_finish_progress(22.0f, 100.0f, 0U), 0.0f));

 /* Finish is rejected until a rival crosses the configured race goal. */
 assert(!boonta_rival_record_finish(&state, 0U, 100.0f, 39.0f));
 assert(!boonta_rival_record_finish(&state, 3U, 100.0f, 39.0f));
 assert(!boonta_rival_record_finish(&state, 0U, 100.0f, NAN));

 state.rival_progress[0] = 100.0f;
 assert(boonta_rival_record_finish(&state, 0U, 100.0f, 39.0f));
 assert(!boonta_rival_record_finish(&state, 0U, 100.0f, 39.5f));
 state.rival_progress[1] = 100.0f;
 assert(boonta_rival_record_finish(&state, 1U, 100.0f, 42.0f));
 assert(state.rival_finished_mask == 0x3U);

 /* Player finishes between those timestamps: only the earlier rival ranks ahead. */
 state.race_seconds = 41.0f;
 state.lap_count = 3U;
 state.last_lap_seconds = 19.0f;
 boonta_race_session_finish_if_complete(&state, 3U);
 assert(state.session_phase == BOONTA_RACE_SESSION_RESULTS);
 assert(nearf(state.player_finish_seconds, 41.0f));
 assert(nearf(state.player_finish_progress, 75.0f));
 assert(nearf(state.rival_finish_progress[2], 80.0f));
 /* Rival 0 finished earlier; rival 2 remained ahead on measured route progress. */
 assert(state.finish_position == 3U);
 assert(!boonta_race_session_should_advance(&state));

 /* Equal finish times tie; captured classification ignores later live-state changes. */
 assert(boonta_race_finish_position_at(&state, 39.0f) == 2U);
 assert(boonta_race_finish_position_at(&state, NAN) == 0U);
 state.distance = 500.0f;
 state.route_progress = 999.0f;
 state.rival_progress[2] = 0.0f;
 assert(boonta_race_finish_position_at(&state, 41.0f) == 3U);
 assert(state.finish_position == 3U);

 boonta_race_state_reset(&state);
 assert(state.finish_position == 0U);
 assert(nearf(state.player_finish_seconds, 0.0f));
 assert(state.rival_finished_mask == 0U);
 assert(nearf(state.rival_finish_seconds[0], 0.0f));
 assert(nearf(state.rival_finish_seconds[1], 0.0f));
 assert(nearf(state.rival_finish_seconds[2], 0.0f));
}

static void invalid_finish_progress_snapshot_tests(void)
{
    BoontaRaceState state = {0};

    boonta_race_state_reset(&state);
    boonta_race_session_start_press(&state);
    state.route_progress = NAN;
    state.rival_progress[0] = 200.0f;
    state.rival_progress[1] = NAN;
    state.rival_progress[2] = 250.0f;
    state.race_seconds = 20.0f;
    state.lap_count = 3U;

    boonta_race_session_finish_if_complete(&state, 3U);

    assert(state.session_phase == BOONTA_RACE_SESSION_RESULTS);
    assert(isnan(state.player_finish_progress));
    assert(isnan(state.rival_finish_progress[1]));
    /* Invalid player route progress suppresses unverified rival-progress ranks. */
    assert(state.finish_position == 1U);
}

static void race_state_reset_tests(void) {
 BoontaRaceState state;
 unsigned int i;

 /* Model the actual terminal state after crossing the third lap boundary. */
 state.distance = 3.0f * BOONTA_TRACK_LENGTH;
 state.lap_count = 3U;
 state.race_seconds = 88.0f;
 state.lap_seconds = 22.0f;
 state.last_lap_seconds = 21.0f;
 state.best_lap_seconds = 19.0f;
 state.speed = 0.9f;
 state.pitch_down = 0.8f;
 state.player_lateral = 2.2f;
 state.lateral_velocity = -0.04f;
 state.boost = 0.1f;
 state.engine_heat = 0.99f;
 state.boost_overheated = 1;
 state.boost_active = 1;
 state.slide_active = 1;
 state.overtake_count = 7U;
 state.session_phase = BOONTA_RACE_SESSION_RESULTS;
 state.player_finish_seconds = 88.0f;
 state.player_finish_progress = 350.0f;
 state.finish_position = 4U;
 state.rival_finished_mask = 0x7U;
 for (i = 0U; i < BOONTA_RIVAL_COUNT; ++i) {
  state.rival_z[i] = 8.0f + (float)i;
  state.rival_finish_seconds[i] = 50.0f + (float)i;
  state.rival_finish_progress[i] = 300.0f + (float)i;
  state.rival_lateral[i] = -1.0f - (float)i;
  state.rival_speed[i] = 0.1f;
 }

 boonta_race_state_reset(&state);

 assert(nearf(state.distance, 0.0f));
 assert(state.lap_count == 0U);
 assert(nearf(state.race_seconds, 0.0f));
 assert(nearf(state.lap_seconds, 0.0f));
 assert(nearf(state.last_lap_seconds, 0.0f));
 assert(nearf(state.best_lap_seconds, 0.0f));
 assert(nearf(state.speed, 0.0f));
 assert(nearf(state.pitch_down, 0.0f));
 assert(nearf(state.player_lateral, 0.0f));
 assert(nearf(state.lateral_velocity, 0.0f));
 assert(nearf(state.boost, 1.0f));
 assert(nearf(state.engine_heat, 0.0f));
 assert(state.boost_overheated == 0);
 assert(state.boost_active == 0);
 assert(state.slide_active == 0);
 assert(state.overtake_count == 0U);
 assert(state.lap_times_recorded_mask == 0U);
 assert(nearf(state.player_finish_seconds, 0.0f));
 assert(nearf(state.player_finish_progress, 0.0f));
 assert(state.finish_position == 0U);
 assert(state.rival_finished_mask == 0U);
 assert(nearf(state.lap_times[0], 0.0f));
 assert(nearf(state.lap_times[1], 0.0f));
 assert(nearf(state.lap_times[2], 0.0f));
 assert(state.session_phase == BOONTA_RACE_SESSION_READY);
 for (i = 0U; i < BOONTA_RIVAL_COUNT; ++i) {
  assert(nearf(state.rival_z[i], boonta_rival_initial_z(i)));
   assert(nearf(state.rival_finish_seconds[i], 0.0f));
   assert(nearf(state.rival_finish_progress[i], 0.0f));

   assert(nearf(state.rival_progress[i], boonta_rival_initial_progress(i)));
   assert(nearf(state.rival_start_progress[i], boonta_rival_initial_progress(i)));
   assert(nearf(state.rival_lateral[i], 0.0f));
  assert(nearf(state.rival_speed[i], boonta_rival_initial_speed(i)));
 }

 /* Defensive no-op for a missing state pointer. */
 boonta_race_state_reset(0);
}

static void invalid_scaled_frame_tests(void) {
 const float invalid_scales[] = { NAN, INFINITY, -INFINITY, -1.0f };
 unsigned int i;

 for (i = 0U; i < sizeof(invalid_scales) / sizeof(invalid_scales[0]); ++i) {
  const float scale = invalid_scales[i];
  assert(nearf(boonta_sanitize_frame_scale(scale), 0.0f));
  assert(nearf(boonta_sanitize_frame_scale(1000.0f), 3.0f));
  assert(nearf(boonta_speed_after_input_scaled(0.5f, 1, 0, scale), 0.5f));
  assert(nearf(boonta_speed_after_input_scaled(0.5f, 1, 0, 1000.0f), 0.536f));
  assert(nearf(boonta_boost_after_frame_scaled(0.5f, 1, scale), 0.5f));
  assert(nearf(boonta_engine_heat_after_frame_scaled(0.5f, 1, scale), 0.5f));
  assert(nearf(boonta_lateral_velocity_after_steering_scaled(0.04f, 1.0f, 0.5f, scale), 0.04f));
  assert(nearf(boonta_lateral_position_after_frame(1.0f, 0.04f, scale), 1.0f));
  assert(nearf(boonta_distance_after_frame_scaled(10.0f, 0.5f, 0, scale), 10.0f));
  assert(nearf(boonta_rival_z_after_frame(-18.0f, 0.5f, scale), -18.0f));
  assert(nearf(boonta_speed_after_offroad_scaled(0.5f, 4.0f, scale), 0.5f));
 }

 /* Every frame-scaled physics helper must apply the same upper bound. */
 assert(nearf(boonta_speed_after_input_scaled(0.5f, 1, 0, 1000.0f), boonta_speed_after_input_scaled(0.5f, 1, 0, 3.0f)));
 assert(nearf(boonta_boost_after_frame_scaled(0.5f, 1, 1000.0f), boonta_boost_after_frame_scaled(0.5f, 1, 3.0f)));
 assert(nearf(boonta_engine_heat_after_frame_scaled(0.5f, 1, 1000.0f), boonta_engine_heat_after_frame_scaled(0.5f, 1, 3.0f)));
 assert(nearf(boonta_lateral_velocity_after_steering_scaled(0.04f, 1.0f, 0.5f, 1000.0f), boonta_lateral_velocity_after_steering_scaled(0.04f, 1.0f, 0.5f, 3.0f)));
 assert(nearf(boonta_lateral_position_after_frame(1.0f, 0.04f, 1000.0f), boonta_lateral_position_after_frame(1.0f, 0.04f, 3.0f)));
 assert(nearf(boonta_distance_after_frame_scaled(10.0f, 0.5f, 0, 1000.0f), boonta_distance_after_frame_scaled(10.0f, 0.5f, 0, 3.0f)));
 assert(nearf(boonta_rival_z_after_frame(-18.0f, 0.5f, 1000.0f), boonta_rival_z_after_frame(-18.0f, 0.5f, 3.0f)));
 assert(nearf(boonta_speed_after_offroad_scaled(0.5f, 4.0f, 1000.0f), boonta_speed_after_offroad_scaled(0.5f, 4.0f, 3.0f)));
 assert(nearf(boonta_lateral_velocity_after_steering_slide_scaled(0.04f, 0.5f, 0.8f, 1, 1000.0f), boonta_lateral_velocity_after_steering_slide_scaled(0.04f, 0.5f, 0.8f, 1, 3.0f)));
 assert(nearf(boonta_distance_after_pitch_scaled(10.0f, 0.5f, 1, 0.7f, 1000.0f), boonta_distance_after_pitch_scaled(10.0f, 0.5f, 1, 0.7f, 3.0f)));
}

static unsigned int simulate_competitive_race_position(int use_opening_boost)
{
 BoontaRaceState state;
 const float lap_distance = 120.0f;
 const float lookahead_curvature = 0.08f;
 unsigned int frame = 0U;
 unsigned int i;

 boonta_race_state_reset(&state);
 boonta_race_session_start_press(&state);
 while (state.session_phase == BOONTA_RACE_SESSION_ACTIVE && frame < 10000U) {
  const float previous_distance = state.distance;
  const unsigned int previous_laps = state.lap_count;
  int boost_active;
  ++frame;

  state.race_seconds = boonta_elapsed_after_frame(state.race_seconds, 1.0f / 60.0f, 1);
  state.lap_seconds = boonta_elapsed_after_frame(state.lap_seconds, 1.0f / 60.0f, 1);
  boost_active = boonta_boost_should_activate_with_heat(
      use_opening_boost && frame <= 90U, 1, state.boost,
      state.engine_heat, state.boost_overheated);
  state.boost_active = boost_active;
  state.boost = boonta_boost_after_frame_scaled(state.boost, boost_active, 1.0f);
  state.engine_heat = boonta_engine_heat_after_frame_scaled(
      state.engine_heat, boost_active, 1.0f);
  state.boost_overheated = boonta_boost_overheated_after_frame(
      state.boost_overheated, state.engine_heat);
  state.speed = boonta_speed_after_input_scaled(state.speed, 1, 0, 1.0f);
  state.distance = boonta_distance_after_pitch_scaled(
      state.distance, state.speed, boost_active, 0.0f, 1.0f);
  state.route_progress = state.distance;
  state.lap_count = boonta_lap_count_after_frame(
      state.lap_count, previous_distance, state.distance, lap_distance);
  if (state.lap_count > previous_laps) {
   state.last_lap_seconds = state.lap_seconds;
   assert(boonta_race_record_lap_time(&state, state.last_lap_seconds));
   state.best_lap_seconds = boonta_best_lap_after_finish(
       state.best_lap_seconds, state.last_lap_seconds);
   state.lap_seconds = 0.0f;
  }

  for (i = 0U; i < BOONTA_RIVAL_COUNT; ++i) {
   const float target_speed = boonta_rival_ai_target_speed(i, lookahead_curvature);
   state.rival_speed[i] = boonta_rival_ai_speed_after_frame(
       state.rival_speed[i], target_speed, 1.0f);
   state.rival_progress[i] = boonta_rival_progress_after_frame(
       state.rival_progress[i], state.rival_speed[i], 1.0f);
   (void)boonta_rival_record_finish(
       &state, i, boonta_rival_finish_progress(
       state.rival_start_progress[i], lap_distance, 3U),
       state.race_seconds);
  }
  boonta_race_session_finish_if_complete(&state, 3U);
 }

 assert(frame < 10000U);
 assert(state.session_phase == BOONTA_RACE_SESSION_RESULTS);
 assert(state.lap_count == 3U);
 assert(state.finish_position >= 1U &&
        state.finish_position <= BOONTA_RACE_PARTICIPANT_COUNT);
 return state.finish_position;
}

static void competitive_race_pace_tests(void)
{
 BoontaRaceState state;
 unsigned int position;

 /* Without boost all three rivals remain ahead on measured progress at the finish. */
 boonta_race_state_reset(&state);
 boonta_race_session_start_press(&state);
 position = simulate_competitive_race_position(0);
 assert(position == BOONTA_RACE_PARTICIPANT_COUNT);

 /* The simplified reference AI remains ahead in this opening-boost scenario too. */
 position = simulate_competitive_race_position(1);
 assert(position == BOONTA_RACE_PARTICIPANT_COUNT);
}

static void camera_follow_damping_tests(void) {
 BoontaCameraState camera = {0};
 BoontaCameraState camera60 = {0};
 BoontaCameraState camera50 = {0};
 BoontaCameraVector position = {0.0f, 2.0f, 3.0f};
 BoontaCameraVector target = {0.0f, 0.0f, 10.0f};
 BoontaCameraVector moved_position = {10.0f, 4.0f, 5.0f};
 BoontaCameraVector moved_target = {10.0f, 1.0f, 12.0f};
 float alpha;

 /* First frame snaps to the requested pose: no origin-to-camera sweep. */
 boonta_camera_state_update(&camera, position, target, 1.0f / 60.0f, 10.0f);
 assert(camera.initialized);
 assert(nearf(camera.position.x, 0.0f));
 assert(nearf(camera.position.y, 2.0f));
 assert(nearf(camera.target.z, 10.0f));

 /* Subsequent frames ease toward the target without teleporting. */
 alpha = boonta_camera_smoothing_alpha(1.0f / 60.0f, 10.0f);
 boonta_camera_state_update(&camera, moved_position, moved_target,
                            1.0f / 60.0f, 10.0f);
 assert(camera.position.x > 0.0f && camera.position.x < moved_position.x);
 assert(nearf(camera.position.x, moved_position.x * alpha));
 assert(camera.target.x > 0.0f && camera.target.x < moved_target.x);

 /* Exponential time response gives the same one-second result at 50/60 Hz. */
 boonta_camera_state_update(&camera60, position, target, 1.0f / 60.0f, 10.0f);
 boonta_camera_state_update(&camera50, position, target, 1.0f / 50.0f, 10.0f);
 {
  int i;
  for (i = 0; i < 60; ++i)
   boonta_camera_state_update(&camera60, moved_position, moved_target,
                              1.0f / 60.0f, 10.0f);
  for (i = 0; i < 50; ++i)
   boonta_camera_state_update(&camera50, moved_position, moved_target,
                              1.0f / 50.0f, 10.0f);
 }
 assert(nearf(camera60.position.x, camera50.position.x));
 assert(nearf(camera60.target.y, camera50.target.y));

 /* Invalid/zero deltas never inject NaNs or move the camera. */
 {
  const float before = camera60.position.x;
  boonta_camera_state_update(&camera60, position, target, NAN, 10.0f);
  assert(nearf(camera60.position.x, before));
  assert(nearf(boonta_camera_smoothing_alpha(INFINITY, 10.0f), 0.0f));
  assert(nearf(boonta_camera_smoothing_alpha(0.02f, NAN), 0.0f));
 }

 /* Long stalls are bounded; reset makes the next frame snap cleanly. */
 assert(nearf(boonta_camera_smoothing_alpha(1.0f, 10.0f),
              boonta_camera_smoothing_alpha(0.05f, 10.0f)));
 boonta_camera_state_reset(&camera60);
 assert(!camera60.initialized);
 boonta_camera_state_update(&camera60, position, target, 1.0f / 60.0f, 10.0f);
 assert(nearf(camera60.position.x, position.x));
 assert(nearf(camera60.target.z, target.z));
}

static void rival_encounter_memory_tests(void)
{
 BoontaRaceState state = {0};
 unsigned int i;

 boonta_race_state_reset(&state);
 for (i = 0U; i < BOONTA_RIVAL_COUNT; ++i) {
  assert(state.rival_rivalry[i] == 0U);
  assert(state.rival_overtakes[i] == 0U);
  assert(state.rival_contacts[i] == 0U);
 }

 boonta_rival_memory_record_event(&state, 1U, BOONTA_RIVAL_EVENT_OVERTAKE);
 assert(state.rival_rivalry[1] == 7U);
 assert(state.rival_overtakes[1] == 1U);
 assert(state.rival_contacts[1] == 0U);
 boonta_rival_memory_record_event(&state, 1U, BOONTA_RIVAL_EVENT_COLLISION);
 assert(state.rival_rivalry[1] == 17U);
 assert(state.rival_overtakes[1] == 1U);
 assert(state.rival_contacts[1] == 1U);
 assert(state.rival_rivalry[0] == 0U);

 state.rival_rivalry[1] = BOONTA_RIVAL_RIVALRY_MAX - 5U;
 state.rival_contacts[1] = 0xffffffffU;
 boonta_rival_memory_record_event(&state, 1U, BOONTA_RIVAL_EVENT_COLLISION);
 assert(state.rival_rivalry[1] == BOONTA_RIVAL_RIVALRY_MAX);
 assert(state.rival_contacts[1] == 0xffffffffU);

 boonta_rival_memory_record_event(&state, BOONTA_RIVAL_COUNT,
                                  BOONTA_RIVAL_EVENT_COLLISION);
 boonta_rival_memory_record_event(&state, 0U, BOONTA_RIVAL_EVENT_NONE);
 boonta_rival_memory_record_event(0, 0U, BOONTA_RIVAL_EVENT_OVERTAKE);
 assert(state.rival_rivalry[0] == 0U);
 assert(boonta_rival_rivalry_after_event(150U, BOONTA_RIVAL_EVENT_NONE) ==
        BOONTA_RIVAL_RIVALRY_MAX);

 boonta_race_state_reset(&state);
 for (i = 0U; i < BOONTA_RIVAL_COUNT; ++i) {
  assert(state.rival_rivalry[i] == 0U);
  assert(state.rival_overtakes[i] == 0U);
  assert(state.rival_contacts[i] == 0U);
 }
}

static void championship_points_follow_fixed_scoring_table(void)
{
    static const unsigned int expected[12] = {
        0U, 15U, 12U, 10U, 8U, 6U, 5U, 4U, 3U, 2U, 1U, 0U
    };
    unsigned int position;
    for (position = 0U; position < 12U; ++position) {
        assert(boonta_championship_points_for_position(position) ==
               expected[position]);
    }
}

static void championship_standings_accumulate_without_race_reset_coupling(void)
{
    BoontaChampionshipStanding standing = {0U, 0U, 0U, 0U, 0U};

    boonta_championship_record_result(&standing, 3U);
    assert(standing.points == 10U);
    assert(standing.races_completed == 1U);
    assert(standing.wins == 0U);
    assert(standing.podiums == 1U);
    assert(standing.best_finish == 3U);

    boonta_championship_record_result(&standing, 1U);
    assert(standing.points == 25U);
    assert(standing.races_completed == 2U);
    assert(standing.wins == 1U);
    assert(standing.podiums == 2U);
    assert(standing.best_finish == 1U);

    boonta_championship_record_result(&standing, 12U);
    assert(standing.points == 25U);
    assert(standing.races_completed == 3U);
    assert(standing.best_finish == 1U);
}

static void championship_ledger_ignores_invalid_results_and_saturates(void)
{
    BoontaChampionshipStanding standing = {0xffffffffU, 0xffffffffU,
                                            0xffffffffU, 0xffffffffU, 0U};
    boonta_championship_record_result(&standing, 0U);
    assert(standing.points == 0xffffffffU);
    assert(standing.races_completed == 0xffffffffU);
    assert(standing.wins == 0xffffffffU);
    assert(standing.podiums == 0xffffffffU);
    assert(standing.best_finish == 0U);

    boonta_championship_record_result(&standing, 1U);
    assert(standing.points == 0xffffffffU);
    assert(standing.races_completed == 0xffffffffU);
    assert(standing.wins == 0xffffffffU);
    assert(standing.podiums == 0xffffffffU);
    assert(standing.best_finish == 1U);

    assert(boonta_unsigned_saturating_add(0xfffffffeU, 5U) == 0xffffffffU);
    assert(boonta_unsigned_saturating_add(12U, 3U) == 15U);
    boonta_championship_record_result(0, 1U);
}


static void championship_standings_use_deterministic_tie_breaks(void)
{
    const BoontaChampionshipStanding points_leader = {30U, 4U, 0U, 2U, 2U};
    const BoontaChampionshipStanding win_leader = {30U, 4U, 1U, 1U, 4U};
    const BoontaChampionshipStanding podium_leader = {30U, 4U, 0U, 3U, 5U};
    const BoontaChampionshipStanding best_finish_leader = {30U, 4U, 0U, 2U, 1U};
    const BoontaChampionshipStanding no_finish = {30U, 4U, 0U, 2U, 0U};
    const BoontaChampionshipStanding exact_tie = {30U, 9U, 0U, 2U, 2U};
    const BoontaChampionshipStanding lower_points = {29U, 99U, 99U, 99U, 1U};

    assert(boonta_championship_compare_standings(&points_leader, &lower_points) == -1);
    assert(boonta_championship_compare_standings(&win_leader, &points_leader) == -1);
    assert(boonta_championship_compare_standings(&podium_leader, &points_leader) == -1);
    assert(boonta_championship_compare_standings(&best_finish_leader, &points_leader) == -1);
    assert(boonta_championship_compare_standings(&points_leader, &no_finish) == -1);
    assert(boonta_championship_compare_standings(&points_leader, &exact_tie) == 0);
    assert(boonta_championship_compare_standings(&lower_points, &points_leader) == 1);
    assert(boonta_championship_compare_standings(0, &points_leader) == 0);
    assert(boonta_championship_compare_standings(&points_leader, 0) == 0);
}


static void championship_order_is_stable_and_respects_output_capacity(void)
{
    const BoontaChampionshipStanding standings[5] = {
        {20U, 2U, 1U, 1U, 1U},
        {30U, 2U, 0U, 2U, 2U},
        {30U, 3U, 0U, 2U, 2U},
        {30U, 1U, 0U, 2U, 2U},
        {10U, 1U, 0U, 0U, 5U}
    };
    unsigned int order[5] = {99U, 99U, 99U, 99U, 99U};
    unsigned int count;

    count = boonta_championship_build_stable_order(standings, 5U, order, 5U);
    assert(count == 5U);
    assert(order[0] == 1U);
    assert(order[1] == 2U);
    assert(order[2] == 3U);
    assert(order[3] == 0U);
    assert(order[4] == 4U);

    count = boonta_championship_build_stable_order(standings, 5U, order, 3U);
    assert(count == 3U);
    assert(order[0] == 1U);
    assert(order[1] == 2U);
    assert(order[2] == 3U);

    assert(boonta_championship_build_stable_order(standings, 5U, order, 0U) == 0U);
    assert(boonta_championship_build_stable_order(0, 5U, order, 5U) == 0U);
    assert(boonta_championship_build_stable_order(standings, 5U, 0, 5U) == 0U);
}


static void championship_event_results_are_idempotent_and_reject_stale_events(void)
{
    BoontaChampionshipState championship;
    boonta_championship_state_reset(&championship);
    assert(championship.last_event_id == 0U);
    assert(championship.recorded_mask == 0U);
    assert(championship.finish_position_mask == 0U);
    assert(championship.standings[0].races_completed == 0U);

    assert(boonta_championship_record_event_result(&championship, 1U, 0U, 1U) == 1);
    assert(championship.standings[0].points == 15U);
    assert(championship.standings[0].races_completed == 1U);
    assert(championship.finish_position_mask == 1U);
    assert(boonta_championship_record_event_result(&championship, 1U, 0U, 1U) == 0);
    assert(championship.standings[0].points == 15U);
    assert(championship.standings[0].races_completed == 1U);

    assert(boonta_championship_record_event_result(&championship, 1U, 1U, 2U) == 1);
    assert(championship.standings[1].points == 12U);
    assert(championship.finish_position_mask == 3U);
    assert(boonta_championship_record_event_result(&championship, 2U, 0U, 3U) == 1);
    assert(championship.standings[0].points == 25U);
    assert(championship.standings[0].races_completed == 2U);
    assert(championship.recorded_mask == 1U);
    assert(championship.finish_position_mask == 4U);
    assert(boonta_championship_record_event_result(&championship, 1U, 2U, 1U) == 0);
    assert(championship.standings[2].races_completed == 0U);

    /* One event cannot award the same finishing place to two racers. */
    assert(boonta_championship_record_event_result(&championship, 2U, 2U, 3U) == 0);
    assert(championship.standings[2].races_completed == 0U);
    /* A rejected duplicate place does not consume the racer's result slot. */
    assert(boonta_championship_record_event_result(&championship, 2U, 2U, 1U) == 1);
    assert(championship.standings[2].races_completed == 1U);
    assert(boonta_championship_record_event_result(&championship, 2U, 3U, 2U) == 1);
    assert(championship.standings[3].races_completed == 1U);

    /* The next event clears only its per-event masks; same places are reusable. */
    assert(boonta_championship_record_event_result(&championship, 3U, 2U, 3U) == 1);
    assert(championship.standings[2].races_completed == 2U);

    assert(boonta_championship_record_event_result(&championship, 3U, 2U, 0U) == 0);
    assert(boonta_championship_record_event_result(&championship, 3U, 2U, 5U) == 0);
    assert(boonta_championship_record_event_result(&championship, 3U, 4U, 1U) == 0);
    assert(boonta_championship_record_event_result(&championship, 0U, 2U, 1U) == 0);
    assert(boonta_championship_record_event_result(0, 3U, 2U, 1U) == 0);
}

int main(void) {
 championship_event_results_are_idempotent_and_reject_stale_events();
 championship_order_is_stable_and_respects_output_capacity();
 championship_standings_use_deterministic_tie_breaks();
 championship_points_follow_fixed_scoring_table();
 championship_standings_accumulate_without_race_reset_coupling();
 championship_ledger_ignores_invalid_results_and_saturates();
 camera_follow_damping_tests();
 race_session_transition_tests();
 normalized_route_progress_is_independent_of_physical_distance();
 race_order_and_finish_tests();
 invalid_finish_progress_snapshot_tests();
 competitive_race_pace_tests();
 race_state_reset_tests();
 finite_clamp_tests();
 frame_scale_tests();
 non_finite_physics_state_tests();
 invalid_scaled_frame_tests();
 cadence_consistency_tests();
 speed_tests();
 boost_tests();
 boost_overheat_tests();
 lap_clock_tests();
 steering_input_tests();
 pitch_tradeoff_tests();
 slide_input_tests();
 slide_drift_tests();
 steering_inertia_tests();
 lap_tests();
 three_lap_finish_tests();
 distance_progression_tests();
 track_scroll_tests();
 simulated_three_lap_run_tests();
 rival_encounter_memory_tests();
 multiple_rival_spacing_tests();
 rival_contact_velocity_tests();

  rival_absolute_progress_tests(); multiframe_rival_contact_tests();
 rival_event_tests();
 overtake_count_tests();
  road_width_alignment_tests();
  offroad_and_rail_tests();
 puts("gameplay-state tests passed");
 return 0;
}
