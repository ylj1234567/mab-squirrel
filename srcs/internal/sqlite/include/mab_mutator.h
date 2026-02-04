#ifndef __MAB_MUTATOR_H__
#define __MAB_MUTATOR_H__

#include <cmath>
#include <map>
#include <vector>

#include "define.h"

// 变异元数据：用于 MAB 反馈归因
struct MutationMeta {
  NODETYPE ir_type = kIR;
  size_t production_id = 0;
  bool valid = false;  // 是否有效的 MAB 变异（非兜底路径）
};

// MAB 臂统计
struct ArmStats {
  double Q = 0.0;       // 收益估计
  int trials = 0;       // 尝试次数
  int successes = 0;    // 成功（新覆盖）次数
  int last_success_t = 0;  // 最后一次成功的全局时间步，用于饱和臂检测
};

// 双层次 MAB 决策引擎
// 位置臂：IR 类型 | 操作臂：产生式 ID（同类型替换）
class MABEngine {
 public:
  MABEngine() : global_t_(0) {}

  // 选择 (IR 类型, 产生式 ID)，传入当前可选的类型及其各自的产生式数量
  void select(const std::vector<NODETYPE>& candidate_types,
              const std::map<NODETYPE, size_t>& type_to_production_count,
              NODETYPE& out_type, size_t& out_production_id);

  // 记录一次尝试（选择该臂并生成变异时调用）
  void record_trial(NODETYPE type, size_t production_id);

  // 反馈更新：该 (type, production_id) 产生了新覆盖
  void update_success(NODETYPE type, size_t production_id);

  void set_last_selection(NODETYPE type, size_t production_id) {
    last_type_ = type;
    last_production_id_ = production_id;
    last_valid_ = true;
  }

  void get_last_selection(NODETYPE& type, size_t& production_id, bool& valid) {
    type = last_type_;
    production_id = last_production_id_;
    valid = last_valid_;
  }

 private:
  int global_t_;
  NODETYPE last_type_;
  size_t last_production_id_;
  bool last_valid_ = false;

  std::map<NODETYPE, ArmStats> position_arms_;
  std::map<std::pair<NODETYPE, size_t>, ArmStats> operation_arms_;

  static constexpr double INIT_EPSILON = 1.0;
  static constexpr int SATURATION_WINDOW = 500;  // 滑动窗口大小

  double get_epsilon(int t);
  void maybe_reset_saturated_arms();
};

#endif
