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

#include "PreprocResult.hpp"

#include <fstream>
#include <iostream>

namespace bipe::api {

PreprocResult::PreprocResult(unsigned origNbVar, size_t origNbClauses,
                             unsigned finalNbVar,
                             std::vector<std::vector<int>> finalClauses,
                             std::vector<int> finalProjected,
                             std::vector<int> finalProtected, double timeSec)
    : origNbVar_(origNbVar),
      origNbClauses_(origNbClauses),
      finalNbVar_(finalNbVar),
      finalClauses_(std::move(finalClauses)),
      finalProjected_(std::move(finalProjected)),
      finalProtected_(std::move(finalProtected)),
      timeSec_(timeSec) {}

void PreprocResult::printDimacs(std::ostream& out) const {
  out << "p cnf " << finalNbVar_ << " " << finalClauses_.size() << "\n";

  if (finalProjected_.size() > 0 && finalProjected_.size() != finalNbVar_) {
    out << "c p show ";
    for (int v : finalProjected_) out << v << " ";
    out << "0\n";
  }

  for (const auto& clause : finalClauses_) {
    for (int lit : clause) out << lit << " ";
    out << "0\n";
  }
}

void PreprocResult::writeDimacs(const std::string& filepath) const {
  std::ofstream outFile(filepath);
  if (!outFile.is_open()) {
    std::cerr << "Error: Could not open file for writing DIMACS: " << filepath << "\n";
    return;
  }
  printDimacs(outFile);
}

}  // namespace bipe::api
