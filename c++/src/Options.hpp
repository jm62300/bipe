#pragma once

#include <string>

#include "optree/OptionGroup.hpp"
#include "src/preproc/OptionPreproc.hpp"
#include "src/utils/Options.hpp"

class Options : public optree::OptionGroup {
 public:
  optree::Option<std::string> input{"input", "Path to get the input file.", ""};
  optree::Option<bool> printCnf{"print-cnf", "Print the CNF formula to stdout.",
                                false};
  bipe::OptionPreproc libOpts;
  Options() : optree::OptionGroup("", "BIPE options") {}

  std::vector<optree::OptionBase*> getAllOptions() override {
    return {&input, &printCnf, &libOpts};
  }
};
