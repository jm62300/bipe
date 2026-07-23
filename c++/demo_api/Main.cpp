/**
 * bipe - API Demonstration
 */

#include <iostream>
#include <vector>

#include "api/Bipe.hpp"

int main(int argc, char** argv) {
  std::cout << "=== Bipe C++ API Demonstration ===\n\n";

  std::string inputFile = (argc > 1) ? argv[1] : "../../instanceTest/cnf2.cnf";
  std::cout << "1. Processing from DIMACS file: " << inputFile << "\n";

  // Create Preprocessor from file path
  bipe::api::Preprocessor preprocFile(inputFile);

  // Customize options if needed
  preprocFile.setAutoConfig(true);

  // Process the formula
  auto resultFile = preprocFile.process();

  std::cout << "\n--- Result Statistics ---\n";
  std::cout << "Original variables:  " << resultFile->getOriginalNbVar() << "\n";
  std::cout << "Original clauses:    " << resultFile->getOriginalNbClauses() << "\n";
  std::cout << "Simplified variables:" << resultFile->getNbVar() << "\n";
  std::cout << "Simplified clauses:  " << resultFile->getNbClauses() << "\n";
  std::cout << "Execution time:      " << resultFile->getExecutionTime() << " seconds\n\n";

  std::cout << "2. Processing from in-memory clause vector:\n";
  // Define custom CNF formula: (1 OR 2) AND (-1 OR 3) AND (-2 OR 3)
  std::vector<std::vector<int>> clauses = {
      {1, 2},
      {-1, 3},
      {-2, 3}
  };

  bipe::api::Preprocessor preprocMem(clauses);
  preprocMem.setProjectedVars({1, 2}); // project over vars 1 and 2

  auto resultMem = preprocMem.process();

  std::cout << "In-memory processed clauses count: " << resultMem->getNbClauses() << "\n";
  std::cout << "Output DIMACS preview:\n";
  resultMem->printDimacs(std::cout);

  std::cout << "\n=== Bipe API Demo Completed Successfully ===\n";
  return 0;
}
