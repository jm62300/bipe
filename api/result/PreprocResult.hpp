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

#include <iostream>
#include <string>
#include <vector>

namespace bipe::api {

/**
 * @brief Container class holding the results of a bipe preprocessing run.
 */
class PreprocResult {
 public:
  PreprocResult(unsigned origNbVar, size_t origNbClauses,
                unsigned finalNbVar, std::vector<std::vector<int>> finalClauses,
                std::vector<int> finalProjected, std::vector<int> finalProtected,
                double timeSec = 0.0);

  unsigned getOriginalNbVar() const { return origNbVar_; }
  size_t getOriginalNbClauses() const { return origNbClauses_; }
  unsigned getNbVar() const { return finalNbVar_; }
  size_t getNbClauses() const { return finalClauses_.size(); }
  double getExecutionTime() const { return timeSec_; }

  const std::vector<std::vector<int>>& getClauses() const { return finalClauses_; }
  const std::vector<int>& getProjectedVars() const { return finalProjected_; }
  const std::vector<int>& getProtectedVars() const { return finalProtected_; }

  /**
   * @brief Writes the simplified CNF formula to a file in DIMACS format.
   * @param filepath Target output file path.
   */
  void writeDimacs(const std::string& filepath) const;

  /**
   * @brief Prints the simplified CNF formula in DIMACS format to an output stream.
   * @param out Target output stream (defaults to std::cout).
   */
  void printDimacs(std::ostream& out = std::cout) const;

 private:
  unsigned origNbVar_;
  size_t origNbClauses_;
  unsigned finalNbVar_;
  std::vector<std::vector<int>> finalClauses_;
  std::vector<int> finalProjected_;
  std::vector<int> finalProtected_;
  double timeSec_;
};

}  // namespace bipe::api
