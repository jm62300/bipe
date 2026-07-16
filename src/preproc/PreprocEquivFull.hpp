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

#include "PreprocBase.hpp"

namespace bipe {

/**
 * @brief Full equivalence preprocessing: backbone + equivalence substitution
 * + clause reduction.
 *
 * Preserves logical equivalence. Does NOT eliminate variables — it only
 * substitutes equivalent literals and removes redundant clauses.
 */
class PreprocEquivFull : public PreprocBase {
 public:
  void run(Problem& problem, const OptionPreproc& options,
           std::ostream& out) override;
};

}  // namespace bipe
