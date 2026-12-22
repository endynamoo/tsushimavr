// DialogueLines: every word the people of a freed village say (docs/DIALOGUE.md, docs/MACRO-LOOP.md
// 6). Written for this mod; none of it is the base game's. Dialogue.h picks from this table and
// carries out nothing itself.
//
// A line is said only when it is true: `need` lists what must hold (all of it), `bar` what must not.
// A fact the game side does not know sets neither of its bits, so nobody claims it.
//
// How they speak: short, dry, about what is in front of them. They have lost nearly everything and
// they do not explain that. No speeches, no "brave warrior", no thanks that asks for an answer.
//   - The player is "you". Never he, she, lord, sir, a name or a trade: nobody here knows more.
//   - Tsushima, 1274. No potatoes, tobacco, cotton, tea in a farmhouse, coins struck here, big saws,
//     seven-day weeks.
//     No clan or temple is named, and no custom is stated as doctrine.
//   - Nothing the player can look at and find false ("the red gate"). Say what people did instead.
//
// Food is one count in the mod and rice when people speak of it, whatever is in the pot.
// The fed and the unfed do not talk alike: the hungry are short, and look at what you carry.
//
// Tokens: {village} {region} {near} {far} {dir} {held} {raids} {days} {fallen} {goods} {works}
// {trial}. A capital first letter ({Raids}) capitalises the word. Limits and tone are checked by
// tests/dialogue_selftest.cpp.
#pragma once

#include <cstdint>

namespace tsv::dialogue {

using Bits = uint64_t;

// What is true now (Dialogue.h BitsOf sets them from the facts).
enum Is : Bits {
    kFirst = 1ull << 0,        // never spoken with this person
    kAgain = 1ull << 1,
    kFreed = 1ull << 2,        // the village's phase
    kRestored = 1ull << 3,
    kThriving = 1ull << 4,
    kDry = 1ull << 5,          // the speaker's temper (one of three, from who they are)
    kTired = 1ull << 6,
    kBlunt = 1ull << 7,
    kRice = 1ull << 8,         // the village's trade
    kBamboo = 1ull << 9,
    kWeavers = 1ull << 10,
    kMine = 1ull << 11,
    kForge = 1ull << 12,
    kTannery = 1ull << 13,
    kSilk = 1ull << 14,
    kMint = 1ull << 15,
    kTimber = 1ull << 16,
    kIzuhara = 1ull << 17,     // the region
    kToyotama = 1ull << 18,
    kKamiagata = 1ull << 19,
    kRaidNew = 1ull << 20,     // a raid was beaten here since they last spoke
    kRaidOne = 1ull << 21,     // one raid in all; two or more
    kRaidMany = 1ull << 22,
    kDays = 1ull << 23,        // the days since it was freed are known (1 or more)
    kLostBefore = 1ull << 24,  // it was retaken once, and freed again
    kStock = 1ull << 25,       // something is waiting
    kNoStock = 1ull << 26,
    kFull = 1ull << 27,        // the store is at its cap
    kHeldNone = 1ull << 28,    // Mongol-held places near: none, one, two or more
    kHeldOne = 1ull << 29,
    kHeldMany = 1ull << 30,
    kNear = 1ull << 31,        // the nearest one is known by name and direction
    kDug = 1ull << 32,         // it is dug in (fort level 2 or 3)
    kNearMarked = 1ull << 33,  // it is on the player's map already
    kAlone = 1ull << 34,       // followers: none, some, as many as may follow
    kParty = 1ull << 35,
    kPartyFull = 1ull << 36,
    kFallenNew = 1ull << 37,   // followers died since they last spoke: any, exactly one, more
    kFallenOne = 1ull << 38,
    kFallenMany = 1ull << 39,
    kRegionFree = 1ull << 40,
    kTrial = 1ull << 41,       // the region's trial is open and its place known
    kNight = 1ull << 42,
    kSoon = 1ull << 43,        // back within minutes; gone for long
    kLong = 1ull << 44,
    kShort = 1ull << 45,       // the purse does not cover what this person asks
    kNoSteel = 1ull << 46,
    kNotRice = 1ull << 47,     // the trade makes something besides Supplies
    kShelf = 1ull << 48,       // the trader's shelf has all its three goods
    kHungry = 1ull << 49,      // the village's needs (Morale.h), each only when known: no food; food met
    kFed = 1ull << 50,
    kFoul = 1ull << 51,        // the well is not clean yet
    kRoofless = 1ull << 52,    // no shelter
    kBare = 1ull << 53,        // the store is empty
    kWorn = 1ull << 54,        // how they are: the lowest morale, the highest
    kSteady = 1ull << 55,
    kLoyal = 1ull << 56,
    kTheirs = 1ull << 57,      // fighters from here follow the player
    kNoneLeft = 1ull << 58,    // nobody more will hire on from here now
    kCarry = 1ull << 59,       // the player carries Food; none
    kNoFood = 1ull << 60,
    kPlenty = 1ull << 61,      // the larder holds more than they need; just enough (kFed too, both)
    kGettingBy = 1ull << 62,
};

enum class Slot : uint8_t {
    Greet, Else, Paid, Fed, News, Marked, Folk, Hired, Trial, Buy, Bought, Swap, SwapFor, Swapped, Failed, Raid, Lost, Shut, Bye, Count
};
inline constexpr int kSlots = static_cast<int>(Slot::Count);

// Who may say it (villages::RoleBit's values, so a mask of roles).
inline constexpr uint8_t kH = 1, kR = 2, kS = 4, kT = 8, kAny = 15;

struct Line {
    uint8_t roles;
    Slot slot;
    Bits need;
    Bits bar;
    const char* text;
};

inline constexpr Line kLines[] = {
    // ===== Anyone: back at the start of the same talk (Else), so nobody greets twice ====================
    {kAny, Slot::Else, 0, 0, "What else?"},
    {kAny, Slot::Else, 0, 0, "Go on."},
    {kAny, Slot::Else, 0, 0, "Is that all of it?"},
    {kAny, Slot::Else, kBlunt, 0, "And?"},
    {kAny, Slot::Else, kTired, 0, "I am still standing. Ask."},
    {kAny, Slot::Else, kDry, 0, "I had nowhere to be."},
    {kH, Slot::Else, 0, 0, "I have until dark. What else?"},
    {kH, Slot::Else, kStock, 0, "The store is where it was."},
    {kR, Slot::Else, 0, 0, "They are watching us talk. Say something useful."},
    {kR, Slot::Else, 0, 0, "Take your time. They did."},
    {kS, Slot::Else, 0, 0, "The fire does not wait. What else?"},
    {kS, Slot::Else, 0, 0, "Talk while I work."},
    {kT, Slot::Else, 0, 0, "Still looking? Good."},
    {kT, Slot::Else, 0, 0, "Put that down and tell me what you want."},

    // ===== The headman ================================================================================
    // --- Greet: the first time
    {kH, Slot::Greet, kFirst, kThriving, "I speak for {village}. What is left of it."},
    {kH, Slot::Greet, kFirst | kDry, 0, "You are what the Mongols are shouting about. Come in off the road."},
    {kH, Slot::Greet, kFirst | kTired, 0, "There were more of us to greet you once. I will have to do."},
    {kH, Slot::Greet, kFirst | kBlunt, 0, "I count people and I count sacks. Both come up short. What do you need?"},
    {kH, Slot::Greet, kFirst | kThriving, 0, "You did the hard part of this. I only keep the count."},
    // --- a raid was held off
    {kH, Slot::Greet, kRaidNew | kRaidOne, 0, "They came back and you were here. That has not happened to us before."},
    {kH, Slot::Greet, kRaidNew | kRaidMany | kDays, 0, "{Raids} raids in {days}. The {works} still stands."},
    {kH, Slot::Greet, kRaidNew | kRaidMany, 0, "{Raids} raids now. They are learning the road. So are we."},
    {kH, Slot::Greet, kRaidNew, 0, "We moved the children's mats away from the gate. It helps them sleep."},
    {kH, Slot::Greet, kRaidNew | kTired, 0, "The raid is over. I keep listening for it anyway."},
    // --- it was lost once
    {kH, Slot::Greet, kLostBefore, 0, "They have had this village more than once. Some here will not unpack."},
    {kH, Slot::Greet, kLostBefore | kBlunt, 0, "You were gone and they came. I say it once. Now we work."},
    // --- the store
    {kH, Slot::Greet, kFull, 0, "The store is full. Take it, or the mice will."},
    {kH, Slot::Greet, kFull | kBlunt, 0, "Full to the door. Nobody works until you empty it."},
    {kH, Slot::Greet, kAgain | kNoStock, 0, "Nothing is ready yet. You cannot shout at {goods}."},
    // --- how they live (Morale.h)
    {kH, Slot::Greet, kHungry, 0, "The pot is on. It is mostly water. Sit anyway."},
    {kH, Slot::Greet, kHungry, 0, "Nobody is shouting. That is how you know they are hungry."},
    {kH, Slot::Greet, kHungry | kNoFood, 0, "They look at your hands before they look at you. Do not mind it."},
    {kH, Slot::Greet, kHungry | kCarry, 0, "I can smell rice on you. So can everyone behind that door."},
    {kH, Slot::Greet, kHungry | kDry, 0, "We boiled the saddle straps yesterday. They were good straps."},
    {kH, Slot::Greet, kHungry | kTheirs, 0, "You feed ours out there. Ask me who feeds the ones in here."},
    {kH, Slot::Greet, kFed, 0, "There was rice left in the pot last night. We all stood and looked at it."},
    {kH, Slot::Greet, kGettingBy, 0, "There is enough. Nobody here has seen more than enough for a while."},
    {kH, Slot::Greet, kPlenty, 0, "Somebody gave a stranger a bowl today and did not come to ask me first."},
    {kH, Slot::Greet, kFoul, 0, "Do not drink here yet. They left a horse in the well."},
    {kH, Slot::Greet, kRoofless, 0, "When it rains, it rains on all of us alike. That is one kind of fair."},
    {kH, Slot::Greet, kBare | kAgain, 0, "The store is swept clean. You can hear yourself in there."},
    {kH, Slot::Greet, kWorn, 0, "Nobody left today. I have started counting that as good news."},
    {kH, Slot::Greet, kSteady, 0, "They heard you coming and nobody hid. I noticed that before they did."},
    {kH, Slot::Greet, kLoyal, 0, "Someone swept the road before you came. Nobody will say who."},
    {kH, Slot::Greet, kLoyal, 0, "Ask for anything. They told me to say that. I told them to be careful."},
    // --- when they were last here, the hour, who is with them
    {kH, Slot::Greet, kSoon, 0, "Back already. Nothing has changed but the light."},
    {kH, Slot::Greet, kLong, 0, "You were gone long enough that people asked. I had no answer for them."},
    {kH, Slot::Greet, kNight, 0, "Speak low. They sleep now. That took a while to come back."},
    {kH, Slot::Greet, kParty, 0, "Those with you can eat here. After the children."},
    {kH, Slot::Greet, kRegionFree, 0, "They tell me {region} is clear of them. I say it quietly, in case."},
    {kH, Slot::Greet, kHeldMany | kNear, 0, "{Near} is still theirs. We hang no lamp on that side."},
    {kH, Slot::Greet, kHeldNone, 0, "No smoke on any side of us. I look every morning."},
    // --- Freed
    {kH, Slot::Greet, kFreed, 0, "Not every house has a roof. We share the ones that do."},
    {kH, Slot::Greet, kFreed, 0, "We dug graves until the rain stopped us. Then we dug again."},
    {kH, Slot::Greet, kFreed, 0, "Half of what you see is borrowed. The other half was left behind."},
    {kH, Slot::Greet, kFreed | kDry, 0, "The Mongols left us a cooking pot. It is a good pot."},
    {kH, Slot::Greet, kFreed | kBlunt, 0, "Ask for what you need. Do not ask how we are."},
    {kH, Slot::Greet, kFreed | kTired, 0, "I count heads at dusk. The number stays the same now."},
    {kH, Slot::Greet, kFreed | kIzuhara, 0, "We saw the sails before anyone believed us. That is all we got for it."},
    {kH, Slot::Greet, kFreed | kToyotama, 0, "The south fell first. It gave us time to hide the seed. Not much else."},
    {kH, Slot::Greet, kFreed | kKamiagata, 0, "They held us longest. There is no door here they did not open."},
    // --- Restored
    {kH, Slot::Greet, kRestored, 0, "People come back by night. They knock first, which is new."},
    {kH, Slot::Greet, kRestored, 0, "Two families argued over a wall today. I was glad to hear it."},
    {kH, Slot::Greet, kRestored, 0, "The houses fill up. Not always with the people who owned them."},
    {kH, Slot::Greet, kRestored | kDry, 0, "Someone complained about the smell of fish. We are a village again."},
    {kH, Slot::Greet, kRestored | kBlunt, 0, "More mouths than last time. More hands too. It comes out even."},
    {kH, Slot::Greet, kRestored | kTired, 0, "I have to learn names again. I had got used to knowing them all."},
    // --- Thriving
    {kH, Slot::Greet, kThriving, 0, "Strangers come here to buy now. I still ask each one where from."},
    {kH, Slot::Greet, kThriving, 0, "The {works} runs from first light. Nobody had to be told."},
    {kH, Slot::Greet, kThriving, 0, "I threw out the list of the missing. No. I put it in a box."},
    {kH, Slot::Greet, kThriving | kDry, 0, "Someone tried to bribe me today. I have never been so proud."},
    {kH, Slot::Greet, kThriving | kTired, 0, "Good days now. I do not trust them, but I count them."},
    {kH, Slot::Greet, kThriving | kBlunt, 0, "We have enough to be robbed of. Keep that in mind when you ride."},

    // --- Paid: the stock was handed over
    {kH, Slot::Paid, 0, 0, "It is counted. Count it again if you like."},
    {kH, Slot::Paid, 0, 0, "Off my list and onto your back. Mind the knots."},
    {kH, Slot::Paid, kFull, 0, "That was the whole store. I can see the back wall again."},
    {kH, Slot::Paid, kHungry, 0, "That was supper. I only mention it."},
    {kH, Slot::Paid, kHungry | kBlunt, 0, "Take it. They are watching you take it."},
    {kH, Slot::Paid, kLoyal, 0, "They packed it themselves. Someone put in more than I wrote down."},
    {kH, Slot::Paid, kFreed, 0, "It is not much. It was not easy to agree on."},
    {kH, Slot::Paid, kRestored, 0, "Take it. We kept our share this time."},
    {kH, Slot::Paid, kThriving, 0, "There will be more. I like being able to say that."},
    {kH, Slot::Paid, kDry, 0, "Do not thank me. I would only have to answer."},
    {kH, Slot::Paid, kBlunt, 0, "Put it where it hurts them."},
    {kH, Slot::Paid, kTired, 0, "That came off other people's backs. Go and use it."},
    {kH, Slot::Paid, kRice, 0, "Hulled and dry. Keep it off wet ground."},
    {kH, Slot::Paid, kBamboo, 0, "Cut green, dried slow. It will not split on you."},
    {kH, Slot::Paid, kWeavers, 0, "Four looms burned. This came off the other three."},
    {kH, Slot::Paid, kMine, 0, "Ore. Three went down for it and three came up. A good day."},
    {kH, Slot::Paid, kForge, 0, "Steel. Last month it was arrowheads. Theirs."},
    {kH, Slot::Paid, kTannery, 0, "The hides are cured. You will smell of it for a day."},
    {kH, Slot::Paid, kSilk, 0, "Silk. It lay under a floor with three children. All of it came out well."},
    {kH, Slot::Paid, kMint, 0, "Silver, by weight. Nobody here strikes coin."},
    {kH, Slot::Paid, kTimber, 0, "Split along the grain, with wedges. Slow, but it lasts."},

    // --- Fed: the player gave them Food
    {kH, Slot::Fed, 0, 0, "Put it down there. No. Nearer the pot."},
    {kH, Slot::Fed, 0, 0, "I will write it down as a loan. Nobody will believe me."},
    {kH, Slot::Fed, 0, 0, "The small ones first. Then the ones who carry water. Then we see."},
    {kH, Slot::Fed, kHungry, 0, "They will eat it standing up. Do not take it badly."},
    {kH, Slot::Fed, kHungry, 0, "Listen. That is everyone chewing. I had forgotten the sound."},
    {kH, Slot::Fed, kDry, 0, "I had a speech for this. It was about dignity. Give me the sack."},
    {kH, Slot::Fed, kTheirs, 0, "Good. I will tell the families that theirs eat as well. Do they?"},

    // --- News: what feeds the raids here
    {kH, Slot::News, kHeldNone, 0, "Nobody left near enough to reach us by dark. That is the whole report."},
    {kH, Slot::News, kHeldNone, 0, "The roads are quiet. Our lookout has started to whittle."},
    {kH, Slot::News, kHeldNone, 0, "Nothing near us flies their banner. Further off, I cannot say."},
    {kH, Slot::News, kHeldOne | kNear, 0, "Only {near} is left near us. I would sleep if it were gone."},
    {kH, Slot::News, kHeldMany | kNear, 0, "{Held} places near us are still theirs. Start with {near}, if you are asking."},
    {kH, Slot::News, kNear, kHeldNone, "{Near} feeds them. It is {far} to the {dir}."},
    {kH, Slot::News, kNear, kHeldNone, "If they come, they come from {near}. We keep someone awake for it."},
    {kH, Slot::News, kNear | kDug, kHeldNone, "{Near} has new stakes every morning. They mean to stay."},
    {kH, Slot::News, kNear | kDug, kHeldNone, "They are digging in at {near}. It will not get easier by waiting."},
    {kH, Slot::News, kNear | kRaidMany, kHeldNone, "{Raids} raids so far. {Near} is how they keep it up."},
    {kH, Slot::News, kNear | kNearMarked, kHeldNone, "{Near}, still. It is on your map. I am only the one who waits."},
    {kH, Slot::News, kHeldOne, kNear, "There is one place near us they still hold. My lookouts disagree on where."},
    {kH, Slot::News, kHeldMany, kNear, "They still hold {held} places around us. I have no names for you."},
    {kH, Slot::News, kHeldOne, kNear, "One of their fires is still lit out there. We take turns staring at it."},
    {kH, Slot::News, kHeldMany, kNear, "{Held} fires at night that are not ours. I count them before I sleep."},

    // --- Marked: the camp is on the map
    {kH, Slot::Marked, 0, 0, "{Near}. To the {dir}. I will tell the watch not to wait up."},
    {kH, Slot::Marked, 0, 0, "It is marked. Others said they would go. You might."},
    {kH, Slot::Marked, kDug, 0, "Marked. They are dug in there. Do not walk up to the front of it."},
    {kH, Slot::Marked, kBlunt, 0, "Marked. Come back by the same road, so we know it is you."},
    {kH, Slot::Marked, kNight, 0, "Marked. It is dark enough to go now. I am not telling you to."},

    // --- People
    {kH, Slot::Folk, kHungry, 0, "A child asked me what rice was like. I said white."},
    {kH, Slot::Folk, kHungry, 0, "Two of them fought over a radish. Then they cut it in half and sat down together."},
    {kH, Slot::Folk, kFed, 0, "Someone burned the rice and they all complained. I let them. It was good to hear."},
    {kH, Slot::Folk, kFoul, 0, "We carry water from the stream. Everyone has a sore shoulder and an opinion."},
    {kH, Slot::Folk, kRoofless, 0, "Six families in one house. They agree on everything but the snoring."},
    {kH, Slot::Folk, kWorn, 0, "They have stopped asking when it ends. I liked it better when they asked."},
    {kH, Slot::Folk, kLoyal, 0, "They argue over who gets to hold your horse. I settle it with straws."},
    {kH, Slot::Folk, kTheirs, 0, "The families ask me where you are taking them. I say, forward."},
    {kH, Slot::Folk, 0, 0, "The children play Mongols and villagers. Nobody wants to be the villagers."},
    {kH, Slot::Folk, kAgain, 0, "Some leave a bowl of rice out for you by the road. I do not stop them."},
    {kH, Slot::Folk, kLostBefore, 0, "The ones who ran a second time came back thinner. They came back."},
    {kH, Slot::Folk, kFreed, 0, "There was a drummer here. The drum is fine."},
    {kH, Slot::Folk, kFreed, 0, "One of us sweeps a house that is not there. We let it be."},
    {kH, Slot::Folk, kFreed, 0, "I keep two tallies. One is for the living. It is the short one."},
    {kH, Slot::Folk, kFreed, 0, "Nobody sings at work yet. I have not asked them to."},
    {kH, Slot::Folk, kRestored, 0, "An old man walked in from the coast with a door on his back. His own door."},
    {kH, Slot::Folk, kRestored, 0, "Two came home the same day. Each had dug a grave for the other."},
    {kH, Slot::Folk, kRestored, 0, "We had a wedding. Short. There was sake for half of it."},
    {kH, Slot::Folk, kRestored, 0, "Someone planted the burned ground. It is coming up thick."},
    {kH, Slot::Folk, kThriving, 0, "The children have stopped hiding food. Most of them."},
    {kH, Slot::Folk, kThriving, 0, "A fight today over the price of squid. Nobody drew a knife. I watched it all."},
    {kH, Slot::Folk, kThriving, 0, "They want to name a horse after you. I told them to ask first."},
    {kH, Slot::Folk, kThriving, 0, "We are digging a second well. People talk about it more than the war."},

    // --- Bye
    {kH, Slot::Bye, 0, 0, "Go, then. We will be here. That is the plan."},
    {kH, Slot::Bye, 0, 0, "If you see smoke here, it should be from cooking."},
    {kH, Slot::Bye, 0, 0, "I will not say be careful. You would only nod."},
    {kH, Slot::Bye, kParty, 0, "Bring back the number you left with."},
    {kH, Slot::Bye, kHungry, 0, "If you pass a rice store, you know where we are."},
    {kH, Slot::Bye, kThriving, 0, "Shut the gate behind you. It works now."},

    // ===== The recruiter ==============================================================================
    {kR, Slot::Greet, kFirst, 0, "I find people who would rather stand than wait. I do not promise they last."},
    {kR, Slot::Greet, kFirst | kDry, 0, "They are fishers and woodcutters. They are angry. That is most of it."},
    {kR, Slot::Greet, kFirst | kBlunt, 0, "You want spears. I have people who have held one since the new moon."},
    {kR, Slot::Greet, kFirst | kTired, 0, "I used to hire for the harvest. It is the same walk, door to door."},
    {kR, Slot::Greet, kFirst, 0, "They will fight for rice. So would you, if you had sat where they sat."},
    {kR, Slot::Greet, kFallenNew, 0, "I heard. I wrote it down before you came."},
    {kR, Slot::Greet, kFallenNew | kFallenOne, 0, "One did not come back. The family knows. You do not have to do that part."},
    {kR, Slot::Greet, kFallenNew | kFallenMany, 0, "{Fallen} did not come back. Do not tell me how. Tell me it was for something."},
    {kR, Slot::Greet, kRaidNew, 0, "They held the gate with you. Now they think they are soldiers."},
    {kR, Slot::Greet, kTrial, 0, "Someone at the fortress is asking for you. Not for help. For a match."},
    {kR, Slot::Greet, kPartyFull, 0, "That is as many as will follow one person. Come when you have fewer. I hope you do not."},
    {kR, Slot::Greet, kParty, 0, "They say you walk in front. That is why anyone still asks me."},
    {kR, Slot::Greet, kParty | kBlunt, 0, "Feed them at night. A hungry spear drops."},
    {kR, Slot::Greet, kAlone | kAgain, 0, "Alone again. It is quieter. It is not better."},
    {kR, Slot::Greet, kShort, kPartyFull | kNoneLeft, "You came without enough rice. They can tell from the way the sack hangs."},
    {kR, Slot::Greet, kShort | kNoFood, kPartyFull | kNoneLeft, "Steel will not do. Cloth will not do. A bowl does it."},
    {kR, Slot::Greet, kNoneLeft, kLoyal, "Nobody else from here yet. Feed the ones who stayed, then ask me again."},
    {kR, Slot::Greet, kNoneLeft | kLoyal, 0, "That is everyone who can walk and hold a spear. I counted twice."},
    {kR, Slot::Greet, kHungry, 0, "They are hungry. It makes them quick to say yes and slow on a hill."},
    {kR, Slot::Greet, kHungry | kDry, 0, "One of them asked if the rice comes before the fighting. I said it had better."},
    {kR, Slot::Greet, kFed, 0, "They have eaten. Now they ask where you are going before they say yes. Be glad."},
    {kR, Slot::Greet, kWorn, 0, "One might go. The rest look at the ground when I ask."},
    {kR, Slot::Greet, kLoyal, 0, "They came to me this time. I had to make them stand in a line."},
    {kR, Slot::Greet, kTheirs, 0, "Their people ask what you feed them. I say, the same as you eat. Is that true?"},
    {kR, Slot::Greet, kNight, 0, "They sleep in their sandals. You can have them now, if you must."},
    {kR, Slot::Greet, kSoon, 0, "That was quick. Did you lose them or find them?"},
    {kR, Slot::Greet, kLong, 0, "They stopped asking when you would come. Then they started again."},
    {kR, Slot::Greet, kRestored, 0, "Three asked me today. One too old, one too young. One will do."},
    {kR, Slot::Greet, kThriving, 0, "There is paid work here now. The ones who still ask me mean it."},
    {kR, Slot::Greet, kHeldMany | kNear, 0, "Everyone here can point to {near} in the dark. That helps me."},
    {kR, Slot::Greet, 0, 0, "No drums and no speeches. Say how many."},
    {kR, Slot::Greet, 0, 0, "I turn away the ones who want to die. It takes time to sort them."},
    {kR, Slot::Greet, 0, 0, "You can teach a grip in a day. The rest they learn or they do not."},
    {kR, Slot::Greet, kTired, 0, "I know every door here now. I know which ones not to knock on."},
    {kR, Slot::Greet, kDry, 0, "Straw hats, straw sandals, one spear each. Try to look impressed."},

    {kR, Slot::Hired, 0, 0, "The rice goes to the family first. That was the bargain."},
    {kR, Slot::Hired, kHungry, 0, "Half of that is eaten already. Give it until the bend in the road."},
    {kR, Slot::Hired, 0, 0, "Walk slowly past the houses. People will want to look."},
    {kR, Slot::Hired, 0, 0, "Learn the name before the first fight. Not after."},
    {kR, Slot::Hired, kDry, 0, "If this one runs, let it happen. They all come back here to me."},
    {kR, Slot::Hired, kPartyFull, 0, "That is all you can lead. It is enough to be seen from far off."},

    {kR, Slot::Trial, kTrial, 0, "Someone waits at {trial}. One blade, no crowd. Supplies will not buy that one."},
    {kR, Slot::Trial, kTrial, 0, "{Trial}. Win, and you do not leave alone. Lose, and I never sent you."},
    {kR, Slot::Trial, kTrial | kTired, 0, "I went to {trial} to ask. I was looked at, and I came home."},

    {kR, Slot::Marked, 0, 0, "On your map. Go rested."},
    {kR, Slot::Marked, 0, 0, "Marked. Nobody has come back from there bragging."},
    {kR, Slot::Marked, kBlunt, 0, "Marked. Eat first."},

    {kR, Slot::Folk, 0, 0, "A spear is cheap. Standing still behind it is what you pay for."},
    {kR, Slot::Folk, 0, 0, "Eighty rode down to the beach that first day. Everyone here can tell you the number."},
    {kR, Slot::Folk, 0, 0, "The young ones want to ride. We have no horses. It saves me an argument."},
    {kR, Slot::Folk, 0, 0, "If they have small children, I say the list is full. The list is never full."},
    {kR, Slot::Folk, 0, 0, "They do not ask what you are. They ask if you win."},
    {kR, Slot::Folk, 0, 0, "Some of them wore a straw hat and carried a sword once. They sold the sword."},
    {kR, Slot::Folk, 0, 0, "The pay stopped and the ronin walked. Here the pay is a bowl. So far it has not stopped."},
    {kR, Slot::Folk, 0, 0, "One came to me from a burned village, still carrying the ladle. I gave out a spear."},
    {kR, Slot::Folk, 0, 0, "A bowl a day. That is the whole bargain. People with banners have offered less."},
    {kR, Slot::Folk, kHungry, 0, "I do not ask if they are brave. I ask when they last ate. It is the better question."},
    {kR, Slot::Folk, kIzuhara, 0, "The divers make good fighters. They know how long they can wait."},

    {kR, Slot::Bye, 0, 0, "I will keep asking. Quietly."},
    {kR, Slot::Bye, 0, 0, "If it goes badly, send one back to tell me."},
    {kR, Slot::Bye, kParty, 0, "Bring them back. I have to live here."},

    // ===== The smith ==================================================================================
    {kS, Slot::Greet, kFirst, 0, "I made nails. Now I make this. Put it on the block."},
    {kS, Slot::Greet, kFirst | kTired, 0, "My teacher is dead and my left ear rings. Speak up."},
    {kS, Slot::Greet, kFirst | kBlunt, 0, "I do not do pretty. If you want pretty, find someone else."},
    {kS, Slot::Greet, kFirst | kDry, 0, "Show me the edge. I will try to keep my face still."},
    {kS, Slot::Greet, kRaidNew, 0, "They came for the anvil. It took four of them to learn it does not move."},
    {kS, Slot::Greet, kRaidNew, 0, "I drowned the fire when they came. It cost me a day. It cost them the forge."},
    {kS, Slot::Greet, kShort, 0, "No Supplies, no charcoal. No charcoal, no fire. You see where this goes."},
    {kS, Slot::Greet, kNoSteel, kShort, "I have a fire and you have no steel. That makes me a cook."},
    {kS, Slot::Greet, kSoon, 0, "Again? It was sharp when you left."},
    {kS, Slot::Greet, kLong, 0, "I thought someone else had your blade by now. Let me see it."},
    {kS, Slot::Greet, kNight, 0, "Good hour for it. You can only read the colour of the steel in the dark."},
    {kS, Slot::Greet, kHungry, 0, "My arms want a bowl before they want a hammer. I will do what I can."},
    {kS, Slot::Greet, kForge, 0, "The whole village smells of my trade now. Nobody has complained to me."},
    {kS, Slot::Greet, kTannery, 0, "They cure hides here. It is the only place I am not the worst smell."},
    {kS, Slot::Greet, kAgain, 0, "You brought it back whole. Most do not."},
    {kS, Slot::Greet, kParty, 0, "Tell your people to stop sharpening on my doorstep."},
    {kS, Slot::Greet, 0, 0, "The edge first. Then we talk."},
    {kS, Slot::Greet, 0, 0, "That has been through bone. Sit. It takes as long as it takes."},
    {kS, Slot::Greet, 0, 0, "Everyone asks for harder. Hard breaks. I will make it right."},
    {kS, Slot::Greet, 0, 0, "Helmets come to me with holes in them. I do not ask whose."},
    {kS, Slot::Greet, kDry, 0, "If it rattles, I can fix it. If you rattle, see someone else."},
    {kS, Slot::Greet, kTired, 0, "I hear hammers when I sleep. It is better than what I heard before."},
    {kS, Slot::Greet, kBlunt, 0, "On the block. Handle toward me."},

    {kS, Slot::Folk, 0, 0, "Quench it badly once and the steel keeps the grudge. It waits for a bad day."},
    {kS, Slot::Folk, 0, 0, "Their bows are horn and sinew. Good work. I would like to hate it more."},
    {kS, Slot::Folk, 0, 0, "Most of what I mend has one hole, in the front. Those people stood."},
    {kS, Slot::Folk, 0, 0, "Half the pots in this village were armour once. There is no shame in it."},
    {kS, Slot::Folk, 0, 0, "They wear less iron than you do, and they tire later. Think about that."},
    {kS, Slot::Folk, 0, 0, "The clay goes on thin at the edge. That is the secret. Knowing it does not help."},
    {kS, Slot::Folk, 0, 0, "I had three apprentices. I have one. That one is careful."},

    {kS, Slot::Bye, 0, 0, "Wipe it dry. Every time."},
    {kS, Slot::Bye, 0, 0, "Do not throw it. I can tell when you throw it."},
    {kS, Slot::Bye, 0, 0, "If it comes to pieces, bring me the pieces."},

    // ===== The trader =================================================================================
    {kT, Slot::Greet, kFirst, 0, "I walked here with what I could carry. Then I put a price on it."},
    {kT, Slot::Greet, kFirst | kDry, 0, "Everything is for sale but the horse. I have had to explain this."},
    {kT, Slot::Greet, kFirst | kTired, 0, "Honest prices. I am too tired for the other kind."},
    {kT, Slot::Greet, kFirst | kBlunt, 0, "Supplies or goods. I do not take coin. Nobody can eat it."},
    {kT, Slot::Greet, kShort, 0, "You can look. Looking is the one thing I give away."},
    {kT, Slot::Greet, kRaidNew, 0, "They knocked over one shelf. I have had worse from customers."},
    {kT, Slot::Greet, kSoon, 0, "You just left. Were the prices better outside?"},
    {kT, Slot::Greet, kLong, 0, "I kept nothing back for you. I thought about it."},
    {kT, Slot::Greet, kNight, 0, "I sleep under the cart. It saves walking. What is it?"},
    {kT, Slot::Greet, kHeldMany, 0, "{Held} of their camps on my roads. I walk at night and pay in sandals."},
    {kT, Slot::Greet, kHeldNone, 0, "The roads are open. I slept on the cart the whole way here."},
    {kT, Slot::Greet, kRegionFree, 0, "With {region} clear I can hear my own cart. It needs grease."},
    {kT, Slot::Greet, kHungry, 0, "I brought pots to a place with nothing to put in them. I have done worse, but not lately."},
    {kT, Slot::Greet, kFed, 0, "They are buying pots again. Nobody buys a pot to look at."},
    {kT, Slot::Greet, kNotRice, 0, "No {goods} on my shelf. They make it here. Ask the headman."},
    {kT, Slot::Greet, kParty, 0, "Your people have been picking things up. They have also been putting them back."},
    {kT, Slot::Greet, kAgain, 0, "Nothing here is new. Some of it is older."},
    {kT, Slot::Greet, 0, 0, "I do not ask what it is for. I have guessed."},
    {kT, Slot::Greet, 0, 0, "Steel sells first. Then cloth, for the same reason."},
    {kT, Slot::Greet, 0, 0, "Mind the pots. They are the only thing here nobody has fought over."},
    {kT, Slot::Greet, kTired, 0, "Sit if you like. The stool is not for sale. I have had offers."},
    {kT, Slot::Greet, kBlunt, 0, "Name it, pay for it, carry it."},
    {kT, Slot::Greet, kDry, 0, "A customer with a sword. I will start with my real prices."},

    {kT, Slot::Buy, 0, 0, "This is the shelf. It changes when I have been walking."},
    {kT, Slot::Buy, 0, 0, "I bring what they do not make here. That is the whole trick."},
    {kT, Slot::Buy, kShelf, 0, "Three things worth the walk this time."},
    {kT, Slot::Buy, kShort, 0, "You are short. The shelf will wait. I might not."},
    {kT, Slot::Buy, kBlunt, 0, "The price is the price."},

    {kT, Slot::Bought, 0, 0, "Yours. One less thing to carry out if they come."},
    {kT, Slot::Bought, 0, 0, "Fair. Check the knots."},
    {kT, Slot::Bought, 0, 0, "Good choice. I say that either way."},

    {kT, Slot::Swap, 0, 0, "Three of yours for one of mine. The other two are my walking."},
    {kT, Slot::Swap, 0, 0, "What have you got too much of?"},
    {kT, Slot::Swap, 0, 0, "Three for one. I did not make the roads."},

    {kT, Slot::SwapFor, 0, 0, "Like for like. I do not turn straw into silk."},
    {kT, Slot::SwapFor, 0, 0, "Three of those. Now pick."},
    {kT, Slot::SwapFor, 0, 0, "I can move that. What do you want for it?"},

    {kT, Slot::Swapped, 0, 0, "Done. We each think we won."},
    {kT, Slot::Swapped, 0, 0, "Three for one. You walk lighter now."},
    {kT, Slot::Swapped, 0, 0, "I know someone who will want those. Do not ask what I will get."},

    {kT, Slot::Folk, 0, 0, "On the coast a knife is cheap now. A cooking pot is not."},
    {kT, Slot::Folk, 0, 0, "I sold rope to a man who wanted it for a boat. There are no boats."},
    {kT, Slot::Folk, 0, 0, "Mongols buy too. I told them the road was worse than it is."},
    {kT, Slot::Folk, 0, 0, "People pay me with family things. Those stay at the bottom of the cart. For now."},
    {kT, Slot::Folk, kNear, kHeldNone, "I went past {near} at night. They were singing. I had expected worse of them."},
    {kT, Slot::Folk, kKamiagata, 0, "The further north I go, the fewer dogs. Then none."},

    {kT, Slot::Bye, 0, 0, "Come back with more than you need."},
    {kT, Slot::Bye, 0, 0, "If the cart is gone, so am I. If only the cart is gone, find it."},
    {kT, Slot::Bye, 0, 0, "Tell people. Not the ones with horses."},

    // ===== When something goes wrong ==================================================================
    // --- Failed: the game side could not carry it out, and nothing changed hands
    {kH, Slot::Failed, 0, 0, "The store is not how I left it. Ask me again."},
    {kH, Slot::Failed, 0, 0, "I gave you a number I cannot fill. Nothing has left the store."},
    {kR, Slot::Failed, 0, 0, "Nobody at the gate. Keep your rice and try me again."},
    {kR, Slot::Failed, 0, 0, "They changed their mind. It happens. You owe nothing."},
    {kS, Slot::Failed, 0, 0, "The fire is down. Give it a moment and ask again."},
    {kS, Slot::Failed, 0, 0, "Not now. The block is not ready for you."},
    {kT, Slot::Failed, 0, 0, "My count is off. No deal, nothing owed."},
    {kT, Slot::Failed, 0, 0, "It was here a moment ago. Keep your side of it for now."},

    // --- Raid: the village came under attack while they spoke. Shortest lines of all.
    {kH, Slot::Raid, 0, 0, "They are here. This can wait. You cannot."},
    {kH, Slot::Raid, 0, 0, "Not now. The gate."},
    {kR, Slot::Raid, 0, 0, "Anyone who can hold a spear is at the gate. Go."},
    {kR, Slot::Raid, 0, 0, "You wanted fighters. Look behind you."},
    {kS, Slot::Raid, 0, 0, "The fire is out. Go with what you are wearing."},
    {kS, Slot::Raid, 0, 0, "Cut now. Sharpen after."},
    {kT, Slot::Raid, 0, 0, "The shop is shut. Get them off my road."},
    {kT, Slot::Raid, 0, 0, "I am under the cart. Go."},

    // --- Lost: the raid took it
    {kH, Slot::Lost, 0, 0, "It is gone. I will get them into the hills. Come back for us."},
    {kH, Slot::Lost, 0, 0, "They have the gate. Do not die for the {works}."},
    {kR, Slot::Lost, 0, 0, "There is nobody left to hire. Run."},
    {kR, Slot::Lost, 0, 0, "Get out. I will find who I can and hide them."},
    {kS, Slot::Lost, 0, 0, "Leave the anvil. They cannot carry it either."},
    {kS, Slot::Lost, 0, 0, "Take the blade and go. I can build another forge."},
    {kT, Slot::Lost, 0, 0, "Take nothing. Go."},
    {kT, Slot::Lost, 0, 0, "They can have the cart. Move."},

    // --- Shut: their part of the village closed while they spoke (no raid: it fell back a phase)
    {kAny, Slot::Shut, 0, 0, "We stop here. Something has changed, and not for the better."},
    {kAny, Slot::Shut, 0, 0, "That is all I can offer now. Come back when things have settled."},
};
inline constexpr int kLineCount = static_cast<int>(sizeof(kLines) / sizeof(kLines[0]));

}  // namespace tsv::dialogue
