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

#include "Preprocessor.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>

#include "c++/src/ParserDimacs.hpp"
#include "src/utils/Timer.hpp"

namespace bipe::api {

Preprocessor::Preprocessor() : nbVar_(0) {}

Preprocessor::Preprocessor(const std::vector<std::vector<int>>& clauses,
                           unsigned nbVar, const OptionPreproc& options)
    : clauses_(clauses), nbVar_(nbVar), options_(options) {
  if (nbVar_ == 0) {
    for (const auto& c : clauses_) {
      for (int lit : c) {
        nbVar_ = std::max<unsigned>(nbVar_, std::abs(lit));
      }
    }
  }
}

Preprocessor::Preprocessor(const std::string& dimacsFilePath,
                           const OptionPreproc& options)
    : options_(options) {
  loadDimacsFile(dimacsFilePath);
}

void Preprocessor::setClauses(const std::vector<std::vector<int>>& clauses,
                             unsigned nbVar) {
  clauses_ = clauses;
  nbVar_ = nbVar;
  if (nbVar_ == 0) {
    for (const auto& c : clauses_) {
      for (int lit : c) {
        nbVar_ = std::max<unsigned>(nbVar_, std::abs(lit));
      }
    }
  }
}

void Preprocessor::addClause(const std::vector<int>& clause) {
  clauses_.push_back(clause);
  for (int lit : clause) {
    nbVar_ = std::max<unsigned>(nbVar_, std::abs(lit));
  }
}

void Preprocessor::loadDimacsFile(const std::string& filepath) {
  ParserDimacs parser;
  ParsedProblem parsedProblem;
  parser.parse_DIMACS(filepath, parsedProblem);

  clauses_ = std::move(parsedProblem.clauses);
  projected_ = std::move(parsedProblem.projected);
  nbVar_ = parsedProblem.nbVar;
}

void Preprocessor::setProjectedVars(const std::vector<int>& projected) {
  projected_ = projected;
}

void Preprocessor::setProtectedVars(const std::vector<int>& protect) {
  protect_ = protect;
}

void Preprocessor::setVarOrder(const std::vector<unsigned>& order) {
  order_ = order;
}

std::unique_ptr<PreprocResult> Preprocessor::process() {
  unsigned origNbVar = nbVar_;
  size_t origNbClauses = clauses_.size();

  if (origNbVar == 0) {
    for (const auto& c : clauses_) {
      for (int lit : c) {
        origNbVar = std::max<unsigned>(origNbVar, std::abs(lit));
      }
    }
  }

  unsigned nbVarWork = origNbVar;
  std::vector<std::vector<int>> clausesWork = clauses_;
  std::vector<int> projectedWork = projected_;
  std::vector<int> protectWork = protect_;
  std::vector<unsigned> orderWork = order_;

  auto start = std::chrono::high_resolution_clock::now();

  bipe::PreprocManager preprocManager;
  preprocManager.run(nbVarWork, clausesWork, projectedWork, protectWork,
                     options_, orderWork);

  auto end = std::chrono::high_resolution_clock::now();
  double durationSec = std::chrono::duration<double>(end - start).count();

  return std::make_unique<PreprocResult>(
      origNbVar, origNbClauses, nbVarWork, std::move(clausesWork),
      std::move(projectedWork), std::move(protectWork), durationSec);
}

}  // namespace bipe::api
