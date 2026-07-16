#pragma once

#include <string>
#include "src/bipartition/option/OptionBackbone.hpp"
#include "src/bipartition/option/OptionDac.hpp"
#include "src/bipartition/option/OptionBipartition.hpp"

#include "optree/OptionGroup.hpp"

namespace bipe {

class BipeOptions : public optree::OptionGroup {
 public:
  optree::Option<bool> B_use_backbone{"B-use-backbone",
                                      "Activate/Deactivate the use of the backbone preprocessing",
                                      true};
  optree::Option<bool> B_use_dac{"B-use-dac",
                                 "Activate/Deactivate the use of the DAC preprocessing",
                                 true};
  optree::Option<bool> B_use_sym{"B-use-sym",
                                 "Generate additional input/output regarding global symmetries.",
                                 false};

  optree::Option<bool> bipartition_use_dac{"bipartition-use-dac",
                                           "Init the bipartition by computing a directed acyclic circuit.",
                                           true};
  optree::Option<bool> bipartition_use_backbone{"bipartition-use-backbone",
                                                "Computing backbone to spot output variables before computing the bipartition.",
                                                true};

  optree::Option<bool> sym_verbosity{"sym-verbosity",
                                     "Activate/Deactivate the messages displayed when computing the symmetries.",
                                     true};
  optree::Option<std::string> sym_path{"sym-path",
                                       "The path where we can get the program used to compute the symmetries.",
                                       "../3rdParty/Shatter/computeSym.sh"};

  bipartition::OptionBackbone backbone;
  bipartition::OptionDac dac;
  bipartition::OptionBipartition bipartition;

  BipeOptions() : optree::OptionGroup("", "Core bipe library options") {}

  std::vector<optree::OptionBase*> getAllOptions() override {
    return {
      &B_use_backbone, &B_use_dac, &B_use_sym,
      &bipartition_use_dac, &bipartition_use_backbone,
      &sym_verbosity, &sym_path,
      &backbone, &dac, &bipartition
    };
  }
};

}  // namespace bipe
