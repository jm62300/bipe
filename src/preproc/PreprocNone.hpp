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
 * @brief No-op preprocessing: leaves the formula unchanged.
 */
class PreprocNone : public PreprocBase {
 public:
  void run(Problem&, const OptionPreproc& options, std::ostream& out) override {
    if (options.verbosity) out << "c [PREPROC] None\n";
  }
};

}  // namespace bipe
