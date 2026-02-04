#include "sqlite.h"

#include <string>
#include <vector>

#include "ast.h"
#include "define.h"
#include "mutator.h"
#include "utils.h"

SQLiteDB *create_sqlite() { return new SQLiteDB; }
SQLiteDB::SQLiteDB() { mutator_ = std::make_unique<Mutator>(); }

bool SQLiteDB::initialize(YAML::Node config) {
  const std::string init_lib_path = config["init_lib"].as<std::string>();
  std::cerr << "Init path" << init_lib_path << std::endl;
  const std::string pragma_path = config["pragma"].as<std::string>();
  std::cerr << "pragma path" << pragma_path << std::endl;
  std::vector<std::string> file_list =
      get_all_files_in_dir(init_lib_path.c_str());
  for (auto &f : file_list) {
    std::cerr << "init lib: " << f << ", status ";
    mutator_->init(f, "", pragma_path);
  }
  return true;
}

bool SQLiteDB::save_interesting_query(const std::string &query) {
  mutator_->on_interesting_query();
  if (Program *program = parser(query)) {
    std::vector<IR *> ir_set;
    IR *ir = program->translate(ir_set);
    ir_set.clear();
    string strip_sql = mutator_->extract_struct(ir);
    // string strip_sql = ir->to_string();
    auto p_strip_sql = parser(strip_sql);
    if (p_strip_sql) {
      auto root_ir = p_strip_sql->translate(ir_set);
      p_strip_sql->deep_delete();
      // mutator_->add_ir_to_library(root_ir);
      mutator_->add_to_library(root_ir);
      deep_delete(root_ir);
    }
    return true;
  }
  return false;
}

size_t SQLiteDB::validate_all(const std::vector<IR *> &ir_set,
                              const std::vector<MutationMeta> &metadata) {
  for (size_t i = 0; i < ir_set.size(); i++) {
    IR *ir = ir_set[i];
    std::string validated_ir = mutator_->validate(ir);
    if (validated_ir.empty()) {
      continue;
    }
    MutationMeta meta;
    if (i < metadata.size()) {
      meta = metadata[i];
    } else {
      meta.valid = false;
    }
    validated_test_cases_.push({std::move(validated_ir), meta});
  }
  return validated_test_cases_.size();
}

bool SQLiteDB::has_mutated_test_cases() {
  return !validated_test_cases_.empty();
}

size_t SQLiteDB::mutate(const std::string &query) {
  std::vector<IR *> ir_set, mutated_tree;
  std::vector<MutationMeta> metadata;
  Program *program_root = parser(query.c_str());
  if (program_root == nullptr) {
    return 0;
  }

  // TODO: Remove this uncessary try.
  // Or we will have exception from the parser?
  try {
    program_root->translate(ir_set);
  } catch (...) {
    for (auto ir : ir_set) {
      delete ir;
    }
    program_root->deep_delete();
  }
  program_root->deep_delete();

  mutator_->mutate_all_mab(ir_set, mutated_tree, metadata);
  deep_delete(ir_set[ir_set.size() - 1]);

  size_t validated_ir_size = validate_all(mutated_tree, metadata);
  for (auto ir : mutated_tree) {
    deep_delete(ir);
  }

  return validated_ir_size;
}

std::string SQLiteDB::get_next_mutated_query() {
  auto top = validated_test_cases_.top();
  validated_test_cases_.pop();
  mutator_->set_last_mutation_meta(top.second);
  return top.first;
}
