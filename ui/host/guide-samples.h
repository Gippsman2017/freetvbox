#ifndef FREETVBOX_GUIDE_SAMPLES_H
#define FREETVBOX_GUIDE_SAMPLES_H

#include <stdint.h>

struct sample_event {
  int channel;
  uint32_t id;
  int64_t start;
  int64_t stop;
  const char *title;
  const char *subtitle;
  const char *description;
  int series;
};

struct sample_channel {
  int number;
  const char *name;
};

static const struct sample_channel sample_channels[] = {
  {1, "10"},
  {2, "ABC TV"},
  {3, "SBS ONE"},
  {7, "7 Sydney"},
  {9, "9HD Sydney"},
  {10, "10 HD"},
  {11, "10 comedy"},
  {20, "ABCTV HD"},
  {22, "ABC Kids/ABC Family"},
  {30, "SBS ONE HD"},
  {31, "SBS2"},
  {72, "7two Sydney"},
  {74, "7mate Sydney"},
  {92, "9GemHD Sydney"},
};

static const struct sample_event sample_events[] = {
  {0, 21796, 1796796000, 1796801401, "10 News",
    "",
    "A bulletin of the day's local and national headlines, followed by sport and "
      "the weather outlook.", 1},
  {0, 12137, 1796801401, 1796803248, "Deal Or No Deal",
    "",
    "A contestant weighs each offer from the banker as the cases are opened, one "
      "after another.", 1},
  {0, 12138, 1796803248, 1796805122, "Millionaire Hot Seat",
    "",
    "Three contestants take turns in the hot seat, answering general knowledge qu"
      "estions against the clock. Each tries to climb the money ladder without a wr"
      "ong answer.", 1},
  {0, 12139, 1796805122, 1796810645, "The Falconio Witness",
    "",
    "A documentary series revisits a well-known criminal case with fresh intervie"
      "ws and records. The evidence is weighed again to see whether the original fi"
      "ndings still stand up.", 1},
  {0, 12163, 1796810645, 1796814102, "The Greatest: TV Commercials",
    "",
    "Panellists look back at memorable television ads from past decades, from cat"
      "chy tunes to cheeky slogans, and share what they recall about the products a"
      "nd the people behind them.", 1},
  {0, 12164, 1796814102, 1796817412, "10's Late News",
    "",
    "A bulletin of the day's local and national headlines, followed by sport and "
      "the weather outlook.", 1},
  {0, 12165, 1796817412, 1796819186, "Two And A Half Men",
    "",
    "A bachelor's calm seaside home is upset when two relatives move in uninvited"
      " and refuse to leave for weeks.", 1},
  {0, 12186, 1796819186, 1796821201, "Two And A Half Men",
    "",
    "A young relative settles in with her grandmother, while a brother's new roma"
      "nce runs into trouble. Both stories end in an awkward dinner.", 1},
  {0, 12187, 1796821201, 1796823001, "Home Shopping",
    "",
    "", 1},
  {1, 21721, 1796797812, 1796801412, "Antiques Roadshow",
    "Experts visit a historic town hall in the north of England, where visitors q"
      "ueue with family treasures. One owner brings along an old toy that stayed bo"
      "xed up for generations. A few pieces turn out to be worth far more than expe"
      "cted.",
    "", 1},
  {1, 2411, 1796801412, 1796803200, "Hard Quiz",
    "Four contestants each face a round of questions on one chosen subject, from "
      "sea animals to old films. A sharp-tongued host keeps the pressure on, and on"
      "ly one contestant wins. The host is blunt about wrong answers.",
    "", 1},
  {1, 2412, 1796803200, 1796805000, "ABC News",
    "Local news for the state, with the main headlines, original reports and inve"
      "stigations. Includes a weather update for the region and the week ahead. Plu"
      "s the latest from the courts and local councils.",
    "", 1},
  {1, 2413, 1796805000, 1796806860, "7.30",
    "A current affairs report on a long-running conflict far from home. Also, the"
      " latest on a data breach at a large retailer, and a look at the future of di"
      "gital security. Reporters speak to people on the ground.",
    "", 1},
  {1, 2720, 1796806860, 1796808637, "Hard Quiz",
    "A new group of contestants take on the host, each with one chosen topic, fro"
      "m sea creatures to a classic film. Viewers can play along from the couch.",
    "", 1},
  {1, 2721, 1796808637, 1796810407, "Separated At Birth",
    "(AD) A festive gathering stirs up old family secrets, while a long-running d"
      "ispute between two relatives reaches breaking point and an old story comes t"
      "o light.",
    "", 1},
  {1, 2722, 1796810407, 1796812256, "Austin",
    "(AD) A woman's wedding plans spiral as family members take over the arrangem"
      "ents. Strange dream-like songs bring buried feelings to the surface, and she"
      " makes a big decision.",
    "", 1},
  {1, 2723, 1796812256, 1796815151, "Celebrity Escape",
    "Near the end of the series, one player receives a private task that works ag"
      "ainst the others.",
    "", 1},
  {1, 12366, 1796815151, 1796817220, "Planet America",
    "A look at American politics as a major tech company comes under scrutiny. Al"
      "so, the year's final votes in the legislature, with several reforms passed a"
      "cross party lines. Analysts weigh in on what comes next. (Final for 2026)",
    "", 1},
  {1, 12367, 1796817220, 1796818120, "ABC Late News",
    "Wrap up the day with the main headlines from around the country and overseas"
      ", along with analysis of what the events mean for viewers at home. Reporters"
      " give background on each story.",
    "", 1},
  {1, 12373, 1796818120, 1796819119, "The Business",
    "A report on rising concern over cyber security at major companies, with expe"
      "rts discussing how the threat is changing. Economists also give their outloo"
      "k for the coming year and what it means for households.",
    "", 1},
  {1, 12374, 1796819119, 1796822179, "Shakedown",
    "(AD) A documentary on a government debt scheme and the families it hurt, tol"
      "d through the people who spoke up and the officials who were slow to respond"
      ".",
    "", 1},
  {2, 21753, 1796799542, 1796801400, "Mastermind",
    "",
    "Four contestants each choose a specialist subject, such as a novel, a sports"
      " career or a classic television series, then face a round of general knowled"
      "ge.", 1},
  {2, 10532, 1796801400, 1796805305, "SBS World News",
    "",
    "A bulletin of the main national and world stories of the day, with reports a"
      "nd analysis from correspondents.", 1},
  {2, 11790, 1796805305, 1796808696, "Michael Palin In Venezuela",
    "Audio Described (AD).",
    "A travel documentary crossing a South American country, from remote wetlands"
      " and old colonial streets to a cocoa farm and a lively street parade in the "
      "capital at night.", 1},
  {2, 11795, 1796808696, 1796811713, "Roland Garros: Between The Lines",
    "",
    "Behind the scenes at a major clay-court tennis tournament as a young player "
      "chases a title and a veteran plays what may be a last match.", 1},
  {2, 11796, 1796811713, 1796814898, "The Lowdown",
    "Audio Described (AD). Consumer Advice: A, L, S, V.",
    "A quiet lake town hides a long secret.", 1},
  {2, 11797, 1796814898, 1796816673, "SBS World News Late",
    "",
    "A bulletin of the main national and world stories of the day, with reports a"
      "nd analysis from correspondents.", 1},
  {2, 11798, 1796816673, 1796820157, "The Corsican Line",
    "Consumer Advice: A, D, L, S, V.",
    "A crime drama set on an island, where an old flame returns and rival gangs g"
      "row restless. A judge builds a case while a gang leader makes private plans "
      "of his own.", 1},
  {2, 11803, 1796820157, 1796823594, "Catch Me A Killer",
    "Audio Described (AD). Consumer Advice: A, L, V.",
    "A crime drama based on true events. Children go missing in a crowded suburb,"
      " and a specialist is called in to find the person responsible while the neig"
      "hbourhood lives in fear.", 1},
  {3, 7107, 1796799570, 1796803200, "Seven News",
    "Live coverage of the day's news from the suburbs, the nation and overseas, p"
      "lus sport and weather. Reports come from the newsroom and the field.",
    "", 1},
  {3, 7108, 1796803200, 1796810370, "Test Cricket",
    "Live coverage of a Test match between two cricket sides, with ball-by-ball c"
      "ommentary from the ground.",
    "", 1},
  {3, 7306, 1796810370, 1796813970, "The Agenda Setters: Cricket",
    "A panel of cricket experts discusses the latest news, the hot topics and ana"
      "lysis from the summer's matches. Fans can also send in questions.",
    "", 1},
  {3, 7307, 1796813970, 1796817915, "Beat The Chasers UK",
    "Contestants take on a team of quiz experts for a shot at a cash prize.",
    "", 1},
  {3, 7544, 1796817915, 1796821225, "Chicago Fire",
    "A fire at a local building hits close to the crew, and a lieutenant sets out"
      " to find who started it. Meanwhile, planned budget cuts force two crew membe"
      "rs to find new ideas.",
    "", 1},
  {4, 21736, 1796799571, 1796803200, "9News",
    "9News",
    "The day's news from the local city, along with national and world stories th"
      "at matter to viewers at home. Includes the weather forecast.", 1},
  {4, 13144, 1796803200, 1796805060, "A Current Affair",
    "A Current Affair",
    "A current affairs program investigating stories on crime, consumer issues, h"
      "ealth and community life, with reports from a team of journalists.", 1},
  {4, 13145, 1796805060, 1796808831, "Taronga: Who's Who In The Zoo",
    "Laughing Lions",
    "Keepers and vets at a zoo care for big cats, giraffes and penguins. A young "
      "bird recovers from a tummy upset, and a new technology trial tracks animal b"
      "ehaviour.", 1},
  {4, 13204, 1796808831, 1796813234, "Budget Battlers",
    "Uki",
    "A family rebuilds after repeated floods, and a team of volunteers steps in t"
      "o make a new house feel like home.", 1},
  {4, 13205, 1796813234, 1796817708, "Love Island Australia",
    "Love Island Australia",
    "New arrivals shake up the villa, and the men face a challenge to win over th"
      "e women. A game night ends with some surprising results. The host announces "
      "a change at the end.", 1},
  {4, 15800, 1796817708, 1796820668, "Croc Country",
    "Croc Country",
    "A presenter travels inland to help on a cattle station, trading horses for m"
      "otorbikes and a helicopter to move a large herd. The day ends at a rodeo, fo"
      "llowed by a trip below ground. The work is hard but the views are worth it.", 1},
  {4, 15801, 1796820668, 1796823286, "Sight Unseen",
    "Family Matters",
    "A former detective who lost her sight is haunted by unfinished cases. A new "
      "partnership with a guide dog trainer gives her a chance to return to work.", 1},
  {5, 21813, 1796796000, 1796801401, "10 News",
    "",
    "A bulletin of the day's local and national headlines, followed by sport and "
      "the weather outlook.", 1},
  {5, 12119, 1796801401, 1796803248, "Deal Or No Deal",
    "",
    "A contestant weighs each offer from the banker as the cases are opened, one "
      "after another.", 1},
  {5, 12120, 1796803248, 1796805122, "Millionaire Hot Seat",
    "",
    "Three contestants take turns in the hot seat, answering general knowledge qu"
      "estions against the clock. Each tries to climb the money ladder without a wr"
      "ong answer.", 1},
  {5, 12121, 1796805122, 1796810645, "The Falconio Witness",
    "",
    "A documentary series revisits a well-known criminal case with fresh intervie"
      "ws and records. The evidence is weighed again to see whether the original fi"
      "ndings still stand up.", 1},
  {5, 12150, 1796810645, 1796814102, "The Greatest: TV Commercials",
    "",
    "Panellists look back at memorable television ads from past decades, from cat"
      "chy tunes to cheeky slogans, and share what they recall about the products a"
      "nd the people behind them.", 1},
  {5, 12151, 1796814102, 1796817412, "10's Late News",
    "",
    "A bulletin of the day's local and national headlines, followed by sport and "
      "the weather outlook.", 1},
  {5, 12152, 1796817412, 1796819186, "Two And A Half Men",
    "",
    "A bachelor's calm seaside home is upset when two relatives move in uninvited"
      " and refuse to leave for weeks.", 1},
  {5, 12175, 1796819186, 1796821201, "Two And A Half Men",
    "",
    "A young relative settles in with her grandmother, while a brother's new roma"
      "nce runs into trouble. Both stories end in an awkward dinner.", 1},
  {6, 21845, 1796799875, 1796801601, "Frasier",
    "",
    "A radio host and his father make a generous offer for a wedding, and his int"
      "erference soon frustrates the bride-to-be. Meanwhile, his brother makes a mi"
      "stake in his love life.", 1},
  {6, 12228, 1796801601, 1796803291, "Frasier",
    "",
    "A radio host becomes the target of on-air pranks.", 1},
  {6, 12229, 1796803291, 1796805015, "Frasier",
    "",
    "A critic's new job makes his brother jealous, so the brother befriends the b"
      "oss's daughter as he angles for a new arts program of his own. Things get co"
      "mplicated when the plan is found out.", 1},
  {6, 12230, 1796805015, 1796806579, "Two And A Half Men",
    "",
    "Two brothers spend an evening with two women in theme park costumes until a "
      "girlfriend's jealousy spoils the night.", 1},
  {6, 12231, 1796806579, 1796808132, "Two And A Half Men",
    "",
    "A hired detective stirs up trouble for a couple, and an elderly housekeeper "
      "tries to keep a friend away from harm. Nobody is who they seem.", 1},
  {6, 12253, 1796808132, 1796809717, "Two And A Half Men",
    "",
    "A rich man goes out with a clumsy model, while his brother has an awkward su"
      "rprise after a night out.", 1},
  {6, 12254, 1796809717, 1796811318, "Becker",
    "",
    "A doctor worries about dating someone younger. At the clinic, a colleague re"
      "ceives some threats.", 1},
  {6, 12255, 1796811318, 1796813027, "Becker",
    "",
    "A doctor inherits a surprising bequest, and a patient has a puzzling heart p"
      "roblem. A friend tries to overlook her new partner's lack of thought for her"
      ". Another day at the clinic.", 1},
  {6, 12256, 1796813027, 1796814679, "Frasier",
    "",
    "After a wedding engagement, a younger brother seems distant, and the family "
      "fears he has gone back to his former partner. His family tries to find out t"
      "he truth.", 1},
  {6, 12257, 1796814679, 1796816506, "Frasier",
    "",
    "A younger brother begins dating a lively waitress from the local cafe, and h"
      "is older brother worries as he takes up her carefree habits. The older man t"
      "ries to keep his cool.", 1},
  {6, 12258, 1796816506, 1796818179, "Frasier",
    "",
    "A radio host is smitten with a woman who closely resembles a relative.", 1},
  {6, 12272, 1796818179, 1796819867, "Reno 911!",
    "",
    "A deputy asks for help with a house move, and a colleague teaches local teen"
      "s what jail is like.", 1},
  {6, 12273, 1796819867, 1796821201, "Reno 911!",
    "",
    "Federal officials train the local police in emergency procedures, and a depu"
      "ty's mother gets into trouble. Not all goes to plan.", 1},
  {6, 12274, 1796821201, 1796823001, "Home Shopping",
    "",
    "", 1},
  {7, 21725, 1796797812, 1796801412, "Antiques Roadshow",
    "Experts visit a historic town hall in the north of England, where visitors q"
      "ueue with family treasures. One owner brings along an old toy that stayed bo"
      "xed up for generations. A few pieces turn out to be worth far more than expe"
      "cted.",
    "", 1},
  {7, 2462, 1796801412, 1796803200, "Hard Quiz",
    "Four contestants each face a round of questions on one chosen subject, from "
      "sea animals to old films. A sharp-tongued host keeps the pressure on, and on"
      "ly one contestant wins. The host is blunt about wrong answers.",
    "", 1},
  {7, 2463, 1796803200, 1796805000, "ABC News",
    "Local news for the state, with the main headlines, original reports and inve"
      "stigations. Includes a weather update for the region and the week ahead. Plu"
      "s the latest from the courts and local councils.",
    "", 1},
  {7, 2464, 1796805000, 1796806860, "7.30",
    "A current affairs report on a long-running conflict far from home. Also, the"
      " latest on a data breach at a large retailer, and a look at the future of di"
      "gital security. Reporters speak to people on the ground.",
    "", 1},
  {7, 2768, 1796806860, 1796808637, "Hard Quiz",
    "A new group of contestants take on the host, each with one chosen topic, fro"
      "m sea creatures to a classic film. Viewers can play along from the couch.",
    "", 1},
  {7, 2769, 1796808637, 1796810407, "Separated At Birth",
    "(AD) A festive gathering stirs up old family secrets, while a long-running d"
      "ispute between two relatives reaches breaking point and an old story comes t"
      "o light.",
    "", 1},
  {7, 2770, 1796810407, 1796812256, "Austin",
    "(AD) A woman's wedding plans spiral as family members take over the arrangem"
      "ents. Strange dream-like songs bring buried feelings to the surface, and she"
      " makes a big decision.",
    "", 1},
  {7, 2771, 1796812256, 1796815151, "Celebrity Escape",
    "Near the end of the series, one player receives a private task that works ag"
      "ainst the others.",
    "", 1},
  {7, 12371, 1796815151, 1796817220, "Planet America",
    "A look at American politics as a major tech company comes under scrutiny. Al"
      "so, the year's final votes in the legislature, with several reforms passed a"
      "cross party lines. Analysts weigh in on what comes next. (Final for 2026)",
    "", 1},
  {7, 12372, 1796817220, 1796818120, "ABC Late News",
    "Wrap up the day with the main headlines from around the country and overseas"
      ", along with analysis of what the events mean for viewers at home. Reporters"
      " give background on each story.",
    "", 1},
  {7, 12381, 1796818120, 1796819119, "The Business",
    "A report on rising concern over cyber security at major companies, with expe"
      "rts discussing how the threat is changing. Economists also give their outloo"
      "k for the coming year and what it means for households.",
    "", 1},
  {7, 12382, 1796819119, 1796822179, "Shakedown",
    "(AD) A documentary on a government debt scheme and the families it hurt, tol"
      "d through the people who spoke up and the officials who were slow to respond"
      ".",
    "", 1},
  {8, 9237, 1796800800, 1796801240, "Bluey",
    "A father heads to work, and the kids invent new games on the trampoline to k"
      "eep the fun going. The game gets more elaborate every minute.",
    "", 1},
  {8, 9238, 1796801240, 1796801694, "Flower and Flour",
    "With the aquarium shut, three friends turn a big carton into a submarine and"
      " set off on a make-believe search for a rare sea creature. Their toy box bec"
      "omes a whole ocean.",
    "", 1},
  {8, 9239, 1796801694, 1796802384, "Ben And Holly's Little Kingdom",
    "Objects keep vanishing around the kingdom, and a wand and a horn are among t"
      "hem. The friends discover tiny thieves at work and ask their queen to return"
      " the missing things. The search takes a long afternoon.",
    "", 1},
  {8, 9240, 1796802384, 1796803079, "Piripenguins",
    "A young penguin plays a news reporter and makes up tales, until they start t"
      "o go wrong.",
    "", 1},
  {8, 9241, 1796803079, 1796803532, "Supertato",
    "(AD) Two vegetable heroes race to find a hidden treasure before a rival gets"
      " there.",
    "", 1},
  {8, 9242, 1796803532, 1796804412, "Batwheels",
    "A villain takes advantage of an empty patrol to cover the city in sauces, an"
      "d the team has to clean up. The team pitches in.",
    "", 1},
  {8, 9243, 1796804412, 1796805048, "Bluey",
    "A family attends swimming classes and must pass both to move up, but the str"
      "ict instructor is hard to impress. Everyone gets splashed along the way.",
    "", 1},
  {8, 9244, 1796805048, 1796805505, "Shaun The Sheep",
    "A farm dog is beaten in a cart race, and a clever sheep decides to help his "
      "friend win the next one. Along the way the pair build a better cart and lear"
      "n a lot about teamwork.",
    "", 1},
  {8, 9245, 1796805505, 1796806892, "Ninjago: Masters Of Spinjitzu",
    "A teenager finds out what his family had to do with in a dangerous plan, and"
      " the team works to free a captive teacher and others held by a pair of villa"
      "ins. Each member of the team has a role in the rescue.",
    "", 1},
  {8, 9303, 1796806892, 1796807983, "Young Sheldon",
    "A mother sends her young son to religion classes after a tabletop game worri"
      "es her, but the lesson sparks his curiosity about other religions. His mothe"
      "r hopes it helps him fit in.",
    "", 1},
  {8, 9304, 1796807983, 1796809185, "Young Sheldon",
    "A request for a new computer leads to a row about money, and the mother and "
      "the twins move out for a while. Meanwhile, a grandmother is happy to have th"
      "e company.",
    "", 1},
  {8, 9305, 1796809185, 1796811867, "Animal Park",
    "A mother hyrax stops feeding her young and is rushed to the vet. Keepers hop"
      "e she recovers in time to return to her babies. The team works through the n"
      "ight.",
    "", 1},
  {8, 9306, 1796811867, 1796814778, "Recipe of the Year",
    "(AD) After many weeks of cooking and trading stories, the finalists come bac"
      "k for one last big challenge in the kitchen. Each cook presents the dish tha"
      "t best sums up what home cooking means to them. (Final)",
    "", 1},
  {8, 9307, 1796814778, 1796817425, "Merlin",
    "A tournament with no rules brings fierce fighters to the city. A small but c"
      "onfident newcomer joins the contest with a hidden advantage and sets his sig"
      "hts on winning. The city's wizard is not impressed.",
    "", 1},
  {8, 9308, 1796817425, 1796818661, "Fresh Off The Boat",
    "A mother takes charge of her sons' school life after hearing about trouble t"
      "here. Meanwhile, a father suspects two relatives are talking about him behin"
      "d his back. Neither plan goes smoothly for long.",
    "", 1},
  {8, 20, 1796818661, 1796819743, "Young Sheldon",
    "A father drives the boys a long way to watch a rocket launch, while the wome"
      "n of the family spend a weekend at the salon. The trip does not go quite as "
      "planned.",
    "", 1},
  {8, 21, 1796819743, 1796820985, "Pokemon the Series: Ruby and Sapphire",
    "Two islands fall into a rivalry over their favourite creatures, and the hero"
      "es try to find out why.",
    "", 1},
  {8, 22, 1796820985, 1796822364, "Dragon Ball Super",
    "A villain's power proves to have limits, so two warriors ask the gods for he"
      "lp. Their combined strength may be enough, and a young traveller gets a chan"
      "ce at payback. The fight draws on all their skills.",
    "", 1},
  {9, 21757, 1796799542, 1796801400, "Mastermind",
    "",
    "Four contestants each choose a specialist subject, such as a novel, a sports"
      " career or a classic television series, then face a round of general knowled"
      "ge.", 1},
  {9, 10680, 1796801400, 1796805305, "SBS World News",
    "",
    "A bulletin of the main national and world stories of the day, with reports a"
      "nd analysis from correspondents.", 1},
  {9, 11794, 1796805305, 1796808696, "Michael Palin In Venezuela",
    "Audio Described (AD).",
    "A travel documentary crossing a South American country, from remote wetlands"
      " and old colonial streets to a cocoa farm and a lively street parade in the "
      "capital at night.", 1},
  {9, 11799, 1796808696, 1796811713, "Roland Garros: Between The Lines",
    "",
    "Behind the scenes at a major clay-court tennis tournament as a young player "
      "chases a title and a veteran plays what may be a last match.", 1},
  {9, 11800, 1796811713, 1796814898, "The Lowdown",
    "Audio Described (AD). Consumer Advice: A, L, S, V.",
    "A quiet lake town hides a long secret.", 1},
  {9, 11801, 1796814898, 1796816673, "SBS World News Late",
    "",
    "A bulletin of the main national and world stories of the day, with reports a"
      "nd analysis from correspondents.", 1},
  {9, 11802, 1796816673, 1796820157, "The Corsican Line",
    "Consumer Advice: A, D, L, S, V.",
    "A crime drama set on an island, where an old flame returns and rival gangs g"
      "row restless. A judge builds a case while a gang leader makes private plans "
      "of his own.", 1},
  {9, 11808, 1796820157, 1796823594, "Catch Me A Killer",
    "Audio Described (AD). Consumer Advice: A, L, V.",
    "A crime drama based on true events. Children go missing in a crowded suburb,"
      " and a specialist is called in to find the person responsible while the neig"
      "hbourhood lives in fear.", 1},
  {10, 21841, 1796798981, 1796801976, "The Curse Of Oak Island",
    "",
    "Researchers follow new leads abroad in the search for a long-lost treasure t"
      "hought to be buried on a small island.", 1},
  {10, 11954, 1796801976, 1796803505, "Jeopardy!",
    "",
    "Contestants are given clues in the form of answers and must reply with the r"
      "ight questions to win the most money.", 1},
  {10, 11955, 1796803505, 1796804984, "Jeopardy!",
    "",
    "Contestants are given clues in the form of answers and must reply with the r"
      "ight questions to win the most money.", 1},
  {10, 11956, 1796804984, 1796805284, "NITV News: Summer Yarns",
    "",
    "A review of news and stories from communities around the country.", 1},
  {10, 11957, 1796805284, 1796808620, "8 Out Of 10 Cats Does Countdown: Xmas",
    "Consumer Advice: A, L, S.",
    "A festive special of a word and number game show, with comedians in two team"
      "s. A dictionary expert and a maths whiz are joined by guests for rounds of p"
      "uzzles.", 1},
  {10, 11958, 1796808620, 1796811654, "Adam Hills: The Last Leg",
    "Consumer Advice: A, L.",
    "A weekly live comedy talk show with three hosts, looking at the week's news "
      "and sharing a few laughs. Guests join in.", 1},
  {10, 20741, 1796811654, 1796814926, "James May's Shed Load Of Ideas",
    "Audio Described (AD). Consumer Advice: A.",
    "Three inventors make a pub game from empty bottles, fix an old games box and"
      " dream up a spray-on snack flavour. One of them also finds a fix for hogging"
      " the blankets.", 1},
  {10, 20742, 1796814926, 1796818251, "Dark Side Of The Ring",
    "Consumer Advice: A, L, V.",
    "A wrestler pushed out of his own company struggles with drink, goes to rehab"
      " and works to rebuild his life.", 1},
  {10, 20743, 1796818251, 1796820259, "Party Down",
    "Audio Described (AD). Consumer Advice: S.",
    "An out-of-work actor goes back to catering and meets his new colleagues, led"
      " by a former friend with a cheerful attitude and big plans. Their first shif"
      "t is a mess.", 1},
  {10, 20744, 1796820259, 1796822147, "Party Down",
    "Audio Described (AD). Consumer Advice: L, S.",
    "At a conservative student event, young guests offer the catering crew advice"
      " on getting ahead. As the night goes on, their ideas look less and less wise"
      ".", 1},
  {11, 5902, 1796797975, 1796801445, "Escape To The Country",
    "A host searches the countryside for a home with a young engaged couple who w"
      "ant to buy their first house together. They have a tight budget and a long w"
      "ish list.",
    "", 1},
  {11, 5903, 1796801445, 1796805060, "Bargain Hunt",
    "A presenter wears a helmet and goes down into old tunnels beneath a historic"
      " city. She explores narrow passages by torchlight, well below the street. Th"
      "e echoes make every step sound louder.",
    "", 1},
  {11, 5904, 1796805060, 1796808860, "Heartbeat",
    "An older man seems to be losing his grip, but two friends try to prove he ca"
      "n stay at home. Meanwhile, a village constable is unhappy about being called"
      " for jury duty.",
    "", 1},
  {11, 15150, 1796808860, 1796816265, "Foyle's War",
    "A detective works out whether a spy was hiding in a wartime agency after an "
      "agent is shot in a failed attack.",
    "", 1},
  {11, 15151, 1796816265, 1796819815, "Escape To The Country",
    "A host searches the countryside for a home with a young engaged couple who w"
      "ant to buy their first house together. They have a tight budget and a long w"
      "ish list.",
    "", 1},
  {11, 15163, 1796819815, 1796824130, "Bargain Hunt",
    "A presenter wears a helmet and goes down into old tunnels beneath a historic"
      " city. She explores narrow passages by torchlight, well below the street. Th"
      "e echoes make every step sound louder.",
    "", 1},
  {12, 2487, 1796800800, 1796803205, "Test Cricket",
    "Live coverage of a Test match between two cricket sides, with ball-by-ball c"
      "ommentary from the ground.",
    "", 1},
  {12, 2488, 1796803205, 1796805065, "Pawn Stars",
    "The shop team admires a vintage roadster, then a relic from an old war arriv"
      "es at the counter, and the staff are caught off guard. A friendly haggle fol"
      "lows over the price.",
    "", 1},
  {12, 2489, 1796805065, 1796806885, "Highway Patrol",
    "A police officer sees a car race out of a lane at high speed. The driving is"
      " not the worst thing the driver has done tonight, as the officer finds when "
      "he checks the boot.",
    "", 1},
  {12, 2748, 1796806885, 1796808880, "Highway Patrol",
    "A fast head-on crash traps people in both cars. Officers take time to piece "
      "together what happened at the busy scene. Paramedics work fast as night fall"
      "s.",
    "", 1},
  {12, 2749, 1796808880, 1796810705, "The Force - Behind The Line",
    "Police search for a suspect in a string of farm thefts. Elsewhere, a driver "
      "makes a wrong turn and ends up driving into the side of a house. Officers al"
      "so deal with a late-night call.",
    "", 1},
  {12, 2750, 1796810705, 1796812625, "The Force - Behind The Line",
    "A look at the often dangerous work of police officers around the country.",
    "", 1},
  {12, 2751, 1796812625, 1796816335, "Caught On Dashcam Holiday Specials",
    "A festive collection of the wildest and most surprising dashcam clips from m"
      "any countries. Some are funny.",
    "", 1},
  {12, 15178, 1796816335, 1796819845, "World's Wildest Police Videos",
    "A double helping of fast pursuits in two US states, a street disturbance, an"
      "d a brave undercover team on a risky drug operation. Every pursuit ends with"
      " an arrest, and a few end badly.",
    "", 1},
  {12, 15187, 1796819845, 1796823485, "World's Wildest Police Videos",
    "A shop robbery leads to a tense stand-off. Later, a night of hard drinking e"
      "nds with a risky jump from a bridge. Police arrive quickly.",
    "", 1},
  {13, 13206, 1796797885, 1796801450, "Yorkshire Auction House",
    "Military Precision",
    "A widow asks for help sorting her late husband's large collection of militar"
      "y items. A couple hope a rare find will pay for a holiday.", 1},
  {13, 13207, 1796801450, 1796804952, "Antiques Roadshow",
    "Hereford",
    "The team starts a special anniversary series with a preview of the places to"
      " come. To open the celebration, they return to the city where the show first"
      " began. Visitors bring along treasures large and small for the experts to va"
      "lue.", 1},
  {13, 13208, 1796804952, 1796806804, "As Time Goes By",
    "As Time Goes By",
    "A visiting producer looks for filming locations. Meanwhile, a couple get som"
      "e an unexpected, pleasant surprise from a relative and his eccentric wife. T"
      "he news cheers up the household.", 1},
  {13, 13267, 1796806804, 1796808636, "As Time Goes By",
    "As Time Goes By",
    "A marriage proposal is accepted, but two friends have barely spoken since. M"
      "eanwhile, a planned surprise party goes badly wrong. Old friends step in to "
      "help, with mixed results.", 1},
  {13, 13268, 1796808636, 1796817444, "You Only Live Twice (1967)",
    "You Only Live Twice",
    "A British agent joins forces with a foreign intelligence service to find who"
      " is hijacking spacecraft before the world is pushed into war. The mission ta"
      "kes him to a remote island hideout.", 1},
  {13, 13269, 1796817444, 1796820823, "Clarkson's Farm",
    "Scheming",
    "A restaurant idea is revived, and there is no time to waste at all.", 1},
  {13, 13341, 1796820823, 1796822635, "As Time Goes By",
    "As Time Goes By",
    "A visiting producer looks for filming locations. Meanwhile, a couple get som"
      "e an unexpected, pleasant surprise from a relative and his eccentric wife. T"
      "he news cheers up the household.", 1},
};

#endif
