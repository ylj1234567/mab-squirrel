#include "../include/mab_mutator.h"

#include <cstdlib>
#include <random>

static int get_rand_int(int range) {
  if (range <= 0) return 0;
  return rand() % range;
}

double MABEngine::get_epsilon(int t) {
  if (t <= 0) return 1.0;
  return 1.0 / static_cast<double>(t);
}

void MABEngine::maybe_reset_saturated_arms() {
  for (auto& p : position_arms_) {
    if (p.second.trials > SATURATION_WINDOW &&
        global_t_ - p.second.last_success_t > SATURATION_WINDOW) {
      p.second.Q = 0;
      p.second.trials = 0;
      p.second.successes = 0;
    }
  }
}

void MABEngine::select(
    const std::vector<NODETYPE>& candidate_types,
    const std::map<NODETYPE, size_t>& type_to_production_count,
    NODETYPE& out_type, size_t& out_production_id) {
  global_t_++;
  maybe_reset_saturated_arms();

  if (candidate_types.empty()) {
    out_type = kIR;
    out_production_id = 0;
    last_valid_ = false;
    return;
  }

  double eps_pos = get_epsilon(global_t_);
  bool explore_pos = (get_rand_int(10000) < static_cast<int>(eps_pos * 10000));

  if (explore_pos) {
    out_type = candidate_types[get_rand_int(candidate_types.size())];
  } else {
    double best_q = -1e9;
    NODETYPE best_type = candidate_types[0];
    for (NODETYPE t : candidate_types) {
      auto it = position_arms_.find(t);
      double q = (it != position_arms_.end() && it->second.trials > 0)
                     ? it->second.Q
                     : 0.0;
      if (q > best_q) {
        best_q = q;
        best_type = t;
      }
    }
    out_type = best_type;
  }

  auto it = type_to_production_count.find(out_type);
  size_t prod_count = (it != type_to_production_count.end()) ? it->second : 1;
  if (prod_count == 0) prod_count = 1;

  double eps_op = get_epsilon(global_t_);
  bool explore_op = (get_rand_int(10000) < static_cast<int>(eps_op * 10000));

  if (explore_op) {
    out_production_id = get_rand_int(prod_count);
  } else {
    double best_q = -1e9;
    size_t best_pid = 0;
    for (size_t p = 0; p < prod_count; p++) {
      auto key = std::make_pair(out_type, p);
      auto oit = operation_arms_.find(key);
      double q = (oit != operation_arms_.end() && oit->second.trials > 0)
                     ? oit->second.Q
                     : 0.0;
      if (q > best_q) {
        best_q = q;
        best_pid = p;
      }
    }
    out_production_id = best_pid;
  }

  last_type_ = out_type;
  last_production_id_ = out_production_id;
  last_valid_ = true;
}

void MABEngine::record_trial(NODETYPE type, size_t production_id) {
  auto& pos_arm = position_arms_[type];
  pos_arm.trials++;
  if (pos_arm.trials > 0) {
    pos_arm.Q = static_cast<double>(pos_arm.successes) / pos_arm.trials;
  }

  auto key = std::make_pair(type, production_id);
  auto& op_arm = operation_arms_[key];
  op_arm.trials++;
  if (op_arm.trials > 0) {
    op_arm.Q = static_cast<double>(op_arm.successes) / op_arm.trials;
  }
}

void MABEngine::update_success(NODETYPE type, size_t production_id) {
  auto& pos_arm = position_arms_[type];
  pos_arm.successes++;
  pos_arm.last_success_t = global_t_;
  if (pos_arm.trials > 0) {
    pos_arm.Q = static_cast<double>(pos_arm.successes) / pos_arm.trials;
  }

  auto key = std::make_pair(type, production_id);
  auto& op_arm = operation_arms_[key];
  op_arm.successes++;
  op_arm.last_success_t = global_t_;
  if (op_arm.trials > 0) {
    op_arm.Q = static_cast<double>(op_arm.successes) / op_arm.trials;
  }
}
