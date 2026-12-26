#include "marginx/cli/options.hpp"

#include <ostream>

namespace marginx {

void print_title(std::ostream& out) {
    out << R"TITLE(
    MM             MM                                         ii                 'XX         XX'
    MMM           MMM                                                              XXX     XXX
    MMMM         MMMM      ......     ..  ....     .....      ..    .. .....        XXX   XXX
    MM MM       MM MM    .aAAAAAa.    RRrr'''   .gGGGGGgg.    II    NN.nNNNNn.        XXxXX
    MM  MM     MM  MM           AA    RR'      .gg      Gg    II    NN      NN         xXx
    MM   MM   MM   MM     aAAAAAAA    RR       gg.      Gg    II    NN      NN        XXxXX
    MM    MM MM    MM    Aa     aAa   RR       gg.      Gg    II    NN      NN      XXX   XXX
    MM     MMM     MM    Aa     aAa   RR        gg     .Gg    II    NN      NN     XXX     XXX
    MM      m      MM     aAAAAAAa    RR         gGGGGGggg    II    NN      NN   .xX         Xx.
                                                        Gg
                                                gg.   .gg
                                                 'gGGGg'
                                                                            Version 1.0
 ~~ Parallel Algorithm with JoSIM ~~

)TITLE";
}

void print_help(std::ostream& out) {
    out << R"HELP( MarginX : Margin Calculator and Circuit Optimizer from Yamanashi Lab, YNU
           Created by Sho Matsuoka (in 2023) and Nakaishi Sotaro (in 2017)

Usage
  MarginX check    CIRCUIT            judge whether the circuit operates
  MarginX margin   CIRCUIT            calculate margins
  MarginX optimize CIRCUIT            optimize the circuit
  MarginX CIRCUIT                     select from the menu
  MarginX -s                          set the JoSIM / JSIM command

CIRCUIT is the file name without extension (.cir or .inp).

Common options
  -j, --judge NAME            judgement file without .txt (default: same as CIRCUIT)
  -o, --output NAME           optimized circuit without .cir (default: CIRCUIT_out)
  -d, --details               show the details of margins
  -f, --figure                show the figure of margins (python3, pandas, matplotlib)
      --simulator josim|jsim
      --simulator-command CMD command or path of the simulator
      --jobs N                number of parallel simulations (default: number of CPUs)
      --timeout SEC           time limit of one simulation (default: 60)

margin
      --method bisect|step    bisect: binary search (default), step: digit by digit
      --sync                  move elements of the same *SYN group together

optimize
      --method cgm|cmm        cgm: Center of Gravity Method (default), cmm: Critical Margin Method
      --score LIST            weights for cgm (default: critical=1)
                              example: critical=1,bias=2   keys: critical bias upper lower
      --seed N                the same seed gives the same result
      --iterations N          default: 500
      --samples N             simulations per iteration (default: 100)
      --cgm-failure-weight W  weight of failed samples (default: 0)

Circuit file
  Names of target elements start with a lowercase letter. A .FILE line and
  '.print phase NAME' lines are required. These lines apply to the element above:
    *FIX   *MIN=x   *MAX=x   *SYN=n

Judgement file (in the same order as .print)
  B1
  100   200   1        begin [ps]   end [ps]   phase [pi]
  300   400   3

Exit code
  0 finished   1 the circuit does not operate   2 wrong arguments
  3 wrong input file   4 simulator failure   130 interrupted
)HELP";
}

}
