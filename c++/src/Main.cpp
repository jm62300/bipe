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

#include <signal.h>
#include <unistd.h>

#include <chrono>
#include <fstream>
#include <iostream>
#include <numeric>
#include <string>
#include <thread>
#include <unordered_set>
#include <vector>

#include "Options.hpp"
#include "ParserDimacs.hpp"
#include "optree/OptionRegistry.hpp"
#include "src/bipartition/methods/Bipartition.hpp"
#include "src/bipartition/methods/Method.hpp"
#include "src/eliminator/Eliminator.hpp"
#include "src/preproc/OptionPreproc.hpp"
#include "src/preproc/PreprocManager.hpp"
#include "src/reducer/Method.hpp"
#include "src/utils/Problem.hpp"
#include "src/utils/Timer.hpp"

bipe::bipartition::Method* methodRun = nullptr;

int main(int argc, char** argv) {
  // Check for --help or -h
  for (int i = 1; i < argc; ++i) {
    std::string arg = argv[i];
    if (arg == "--help" || arg == "-h") {
      optree::OptionRegistry registry;
      Options options;
      options.registerTo(registry);
      registry.displayHelp(std::cout);
      return 0;
    }
  }

  // Preprocess argv to translate -i to --input and -m to --method
  std::vector<char*> new_argv;
  new_argv.push_back(argv[0]);
  for (int i = 1; i < argc; ++i) {
    if (std::string(argv[i]) == "-i") {
      new_argv.push_back(const_cast<char*>("--input"));
    } else if (std::string(argv[i]) == "-m") {
      new_argv.push_back(const_cast<char*>("--method"));
    } else {
      new_argv.push_back(argv[i]);
    }
  }

  // get the options.
  optree::OptionRegistry registry;
  Options options;
  options.registerTo(registry);
  registry.parseArgv(new_argv.size(), new_argv.data());

  if (options.input.get().empty()) {
    std::cerr << "Error: Option --input (-i) is required.\n";
    registry.displayHelp(std::cerr);
    return 1;
  }

  std::cout << "c [BIPE] Parsing options done\n";

  // parse the problem.
  std::cout << "c [BIPE] Input: " << options.input.get() << "\n";
  ParserDimacs parser;
  ParsedProblem parsedProblem;
  parser.parse_DIMACS(options.input.get(), parsedProblem);
  std::cout << "c [BIPE] Parsing input done\n";

  // set the alarm if needed.
  if (options.libOpts.timeout.get() != 0)
    std::cout << "c [BIPE] A timeout is set to: "
              << options.libOpts.timeout.get() << "\n";
  else
    std::cout << "c [BIPE] No timeout\n";



  // ── Standard CNF preprocessing ─────────────────────────────────────────────
  // The auto-config selector (--preproc.auto-config) is applied inside
  // PreprocManager::run so every library client gets it, not just this CLI.
  bipe::PreprocManager preprocManager;
  preprocManager.run(parsedProblem.nbVar, parsedProblem.clauses,
                     parsedProblem.projected, std::vector<int>(),
                     options.libOpts);

  if (options.printCnf.get()) parsedProblem.display(std::cout);
}
