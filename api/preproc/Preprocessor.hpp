/**
 * bipe
 *  Copyright (C) 2021  Lagniez Jean-Marie
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU Affero General Public License as published
 *  by the Free Software Foundation, either version 3 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU Affero General Public License for more details.
 *
 *  You should have received a copy of the GNU Affero General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
#pragma once

#include <istream>
#include <memory>
#include <string>
#include <vector>

#include "api/result/PreprocResult.hpp"
#include "src/preproc/OptionPreproc.hpp"
#include "src/preproc/PreprocManager.hpp"

namespace bipe::api {

/**
 * @brief High-level API class for driving bipe CNF preprocessing.
 */
class Preprocessor {
 public:
  Preprocessor();

  /**
   * @brief Construct Preprocessor with in-memory clauses.
   * @param clauses Formula clauses.
   * @param nbVar Number of variables (0 for auto-detect).
   * @param options Preprocessing options.
   */
  Preprocessor(const std::vector<std::vector<int>>& clauses, unsigned nbVar = 0,
               const OptionPreproc& options = OptionPreproc());

  /**
   * @brief Construct Preprocessor from a DIMACS file path.
   * @param dimacsFilePath Path to input DIMACS file.
   * @param options Preprocessing options.
   */
  Preprocessor(const std::string& dimacsFilePath,
               const OptionPreproc& options = OptionPreproc());

  /**
   * @brief Set clauses and total variable count.
   */
  void setClauses(const std::vector<std::vector<int>>& clauses, unsigned nbVar = 0);

  /**
   * @brief Add a single clause to the formula.
   */
  void addClause(const std::vector<int>& clause);

  /**
   * @brief Load CNF formula from a DIMACS file.
   */
  void loadDimacsFile(const std::string& filepath);

  /**
   * @brief Set projected variables (candidates for bipartition elimination).
   */
  void setProjectedVars(const std::vector<int>& projected);

  /**
   * @brief Set protected variables (never eliminated).
   */
  void setProtectedVars(const std::vector<int>& protect);

  /**
   * @brief Set variable ordering for EQUIV_ORDERED method.
   */
  void setVarOrder(const std::vector<unsigned>& order);

  /**
   * @brief Get options reference for direct customization.
   */
  OptionPreproc& getOptions() { return options_; }
  const OptionPreproc& getOptions() const { return options_; }

  /**
   * @brief Set preprocessing options.
   */
  void setOptions(const OptionPreproc& options) { options_ = options; }

  /**
   * @brief Convenient helper to set preprocessing method.
   */
  void setPreprocMethod(PreprocMethod method) { options_.optionPreprocMethod.set(method); }

  /**
   * @brief Convenient helper to enable/disable auto-config.
   */
  void setAutoConfig(bool enable) { options_.autoConfig.set(enable); }

  /**
   * @brief Execute preprocessing and return structured result.
   */
  std::unique_ptr<PreprocResult> process();

 private:
  std::vector<std::vector<int>> clauses_;
  unsigned nbVar_ = 0;
  std::vector<int> projected_;
  std::vector<int> protect_;
  std::vector<unsigned> order_;
  OptionPreproc options_;
};

}  // namespace bipe::api
