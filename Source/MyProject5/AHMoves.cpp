#include "AHMoves.h"

namespace AHMovesLocal
{
    using namespace EAHPart;

    static TArray<FAHSwing> MakeSwings()
    {
        TArray<FAHSwing> All;
        const auto Add = [&](const TCHAR* Name, const TCHAR* Move, float From, float Go, float There, float Done, float Tell, float Fast, float Open, uint8 With, float Near, float Far, float Reach, float Lunge, float Hurts, int32 Aims) -> FAHSwing&
        {
            FAHSwing& S = All.AddDefaulted_GetRef();
            S.Name = Name; S.Move = Move;
            S.From = From; S.Go = Go; S.There = There; S.Done = Done;
            S.Tell = Tell; S.Fast = Fast; S.Open = Open;
            S.With = With;
            S.Near = Near; S.Far = Far; S.Reach = Reach; S.Lunge = Lunge;
            S.Hurts = Hurts; S.Aims = Aims;
            return S;
        };
        //    name                    what it plays            in    go    there done   tell  fast  open  with          near  far  reach lunge hurts aims
        {   FAHSwing& S = Add(TEXT("Overhead"), TEXT("*Attack"),       0.35f, 1.20f, 1.47f, 2.70f, 0.85f, 0.20f, 1.05f, Hands,        50.f, 240.f, 72.f, 110.f, 1.45f, 0); S.Push = 340.f; S.Size = 12.f; }
        {   FAHSwing& S = Add(TEXT("Punch"),    TEXT("*Punch"),        0.04f, 0.46f, 0.65f, 1.02f, 0.52f, 0.14f, 0.60f, Hands,         0.f, 185.f, 66.f,  60.f, 1.05f, 0); S.Push = 240.f; }
        {   FAHSwing& S = Add(TEXT("Headbutt"), TEXT("*Headbutt"),     0.45f, 1.00f, 1.23f, 2.10f, 0.60f, 0.16f, 0.95f, Head,          0.f, 165.f, 60.f,  85.f, 1.25f, 0); S.Push = 300.f; S.Size = 18.f; }
        {   FAHSwing& S = Add(TEXT("Swipe"),    TEXT("Hit_Swipe"),     0.12f, 0.66f, 0.98f, 1.80f, 0.58f, 0.20f, 0.80f, HandL,        40.f, 260.f, 82.f, 130.f, 1.20f, 0); S.Push = 300.f; }
        {   FAHSwing& S = Add(TEXT("Snatch"),   TEXT("Hit_Snatch"),    0.00f, 0.29f, 0.42f, 0.90f, 0.46f, 0.11f, 0.45f, HandL,         0.f, 175.f, 72.f,  60.f, 0.75f, 1); S.Push = 120.f; }
        {   FAHSwing& S = Add(TEXT("Straight"), TEXT("Hit_Straight"),  0.05f, 0.40f, 0.63f, 1.35f, 0.52f, 0.15f, 0.62f, HandR,         0.f, 205.f, 88.f,  75.f, 1.05f, 1); S.Push = 330.f; }
        {   FAHSwing& S = Add(TEXT("High"),     TEXT("Hit_High"),      0.05f, 0.55f, 0.85f, 1.50f, 0.62f, 0.18f, 0.66f, HandR,        20.f, 215.f, 76.f,  95.f, 1.20f, 0); S.Push = 280.f; }
        {   FAHSwing& S = Add(TEXT("Low"),      TEXT("Hit_Low"),       0.05f, 0.42f, 0.68f, 1.55f, 0.58f, 0.16f, 0.72f, HandR,         0.f, 200.f, 80.f,  85.f, 0.90f, 2); S.Push = 260.f; S.Does = EAHDoes::Wind; }
        {   FAHSwing& S = Add(TEXT("Chop"),     TEXT("Hit_Chop"),      0.10f, 0.78f, 0.99f, 1.55f, 0.78f, 0.16f, 0.85f, Hands,        40.f, 260.f, 78.f, 110.f, 1.70f, 0); S.Push = 320.f; S.Longer = 46.f; S.Size = 7.f; }
        {   FAHSwing& S = Add(TEXT("Slam"),     TEXT("Hit_Slam"),      0.05f, 0.80f, 1.21f, 1.78f, 0.85f, 0.26f, 1.20f, Hands,        60.f, 280.f, 86.f, 135.f, 1.75f, 1); S.Push = 520.f; S.Size = 17.f; S.bThrough = true; }
        {   FAHSwing& S = Add(TEXT("Lunge"),    TEXT("Hit_Lunge"),     0.00f, 0.20f, 0.47f, 1.15f, 0.55f, 0.27f, 0.85f, Hands,       150.f, 360.f, 72.f, 280.f, 1.10f, 1); S.Push = 380.f; }
        {   FAHSwing& S = Add(TEXT("Kick"),     TEXT("Hit_Kick"),      0.05f, 0.50f, 0.68f, 1.20f, 0.56f, 0.17f, 0.70f, FootR,         0.f, 200.f, 80.f,  80.f, 0.95f, 3); S.Push = 200.f; S.Size = 13.f; S.Does = EAHDoes::Trip; }
        // ---- somebody's own
        {   FAHSwing& S = Add(TEXT("Hold"),     TEXT("Hit_Lunge"),     0.00f, 0.20f, 0.47f, 1.15f, 0.62f, 0.27f, 0.90f, Hands,       110.f, 330.f, 66.f, 240.f, 0.35f, 1); S.Push = 0.f; S.Size = 14.f; S.Does = EAHDoes::Hold; S.Grip = 1.7f; }
        {   FAHSwing& S = Add(TEXT("Baton"),    TEXT("Hit_Chop"),      0.10f, 0.78f, 0.99f, 1.55f, 0.74f, 0.16f, 0.90f, HandR,        40.f, 280.f, 78.f, 130.f, 1.35f, 0); S.Push = 340.f; S.Longer = 58.f; S.Size = 6.f; }
        {   FAHSwing& S = Add(TEXT("Hook"),     TEXT("Hit_Hook"),      0.20f, 0.72f, 1.05f, 1.60f, 0.80f, 0.27f, 1.35f, HandR,        70.f, 380.f, 104.f, 160.f, 1.15f, 1); S.Push = -760.f; S.Longer = 40.f; S.Size = 11.f; S.Does = EAHDoes::Hook; }
        {   FAHSwing& S = Add(TEXT("Crook"),    TEXT("Hit_Hook"),      0.20f, 0.72f, 1.05f, 1.60f, 0.78f, 0.27f, 1.20f, HandR,        60.f, 340.f, 104.f, 130.f, 1.10f, 1); S.Push = -620.f; S.Longer = 12.f; S.Size = 13.f; S.Does = EAHDoes::Hook; S.bOther = true; }
        {   FAHSwing& S = Add(TEXT("Throat"),   TEXT("Hit_Lunge"),     0.00f, 0.20f, 0.47f, 1.15f, 0.66f, 0.24f, 0.95f, Hands,        90.f, 320.f, 78.f, 215.f, 0.45f, 0); S.Push = 0.f; S.Size = 14.f; S.Does = EAHDoes::Hold; S.Grip = 1.8f; }
        {   FAHSwing& S = Add(TEXT("Leap"),     TEXT("Hit_Leap"),      0.05f, 0.72f, 1.20f, 1.90f, 0.62f, 0.44f, 1.30f, EAHPart::Hands | EAHPart::Head, 170.f, 470.f, 52.f, 430.f, 1.35f, 0); S.Push = 420.f; S.Size = 14.f; S.Does = EAHDoes::Bite; S.Grip = 1.25f; S.Leaps = 215.f; }
        {   FAHSwing& S = Add(TEXT("Boots"),    TEXT("Hit_Kick"),      0.05f, 0.50f, 0.68f, 1.20f, 0.50f, 0.15f, 0.75f, FootR,         0.f, 190.f, 72.f, 110.f, 1.25f, 3); S.Push = 260.f; S.Size = 14.f; S.Does = EAHDoes::Trip; S.bThrough = true; }
        {   FAHSwing& S = Add(TEXT("Cleaver"),  TEXT("Hit_Chop"),      0.10f, 0.78f, 0.99f, 1.55f, 0.66f, 0.15f, 0.80f, HandR,        20.f, 230.f, 56.f, 130.f, 1.90f, 2); S.Push = 220.f; S.Longer = 30.f; S.Size = 7.f; }
        {   FAHSwing& S = Add(TEXT("Shake"),    TEXT("Hit_Snatch"),    0.00f, 0.29f, 0.42f, 0.90f, 0.95f, 0.13f, 0.70f, HandL,         0.f, 230.f, 78.f,  90.f, 0.40f, 1); S.Push = 0.f; S.Size = 13.f; S.Does = EAHDoes::Hold; S.Grip = 2.0f; S.bThrough = true; }
        {   FAHSwing& S = Add(TEXT("Grope"),    TEXT("Hit_Lunge"),     0.00f, 0.20f, 0.47f, 1.15f, 0.50f, 0.32f, 0.70f, Hands,        30.f, 230.f, 72.f, 110.f, 1.05f, 0); S.Push = 160.f; S.Size = 13.f; }
        {   FAHSwing& S = Add(TEXT("Drag"),     TEXT("Hit_Lunge"),     0.00f, 0.20f, 0.47f, 1.15f, 0.58f, 0.22f, 0.95f, Hands,        60.f, 300.f, 88.f, 190.f, 1.15f, 0); S.Push = -420.f; S.Size = 13.f; S.Does = EAHDoes::Hook; }
        return All;
    }

    static TArray<FAHManners> MakeManners()
    {
        TArray<FAHManners> All;
        const auto Add = [&](const TCHAR* Who, const TCHAR* Idle, std::initializer_list<const TCHAR*> Gaits, const TCHAR* Ready, std::initializer_list<const TCHAR*> Hunts, std::initializer_list<const TCHAR*> Swings) -> FAHManners&
        {
            FAHManners& M = All.AddDefaulted_GetRef();
            M.Who = Who;
            M.Idle = Idle;
            M.Ready = Ready;
            int32 i = 0;
            for (const TCHAR* G : Gaits) if (i < 3) M.Gaits[i++] = G;
            i = 0;
            for (const TCHAR* G : Hunts) if (i < 3) M.Hunts[i++] = G;
            i = 0;
            for (const TCHAR* G : Swings) if (i < 5) M.Swings[i++] = G;
            return M;
        };
        //  who                      waiting               wandering                                                 on to you              coming for you                                                          and what it does about it
        // four sorts of husk, so no two together walk alike
        Add(TEXT("Husk0"),           TEXT("Wait_Weary"),   { TEXT("Walk_DragLeg"), TEXT("Walk_Limp") },              TEXT("*Idle"),         { TEXT("Walk_Wounded"), TEXT("Walk_Limp"), TEXT("*Run") },             { TEXT("Overhead"), TEXT("Swipe"), TEXT("Headbutt"), TEXT("Lunge") });
        Add(TEXT("Husk1"),           TEXT("*Idle"),        { TEXT("Walk_Zombie"), TEXT("Walk_Stumble") },            TEXT("Wait_Drunk"),    { TEXT("Walk_Zombie"), TEXT("Walk_Stumble"), TEXT("*Run") },           { TEXT("Punch"), TEXT("Swipe"), TEXT("Overhead"), TEXT("Lunge") });
        Add(TEXT("Husk2"),           TEXT("Wait_Drunk"),   { TEXT("Walk_Wounded"), TEXT("Walk_Belly") },             TEXT("Wait_Weary"),    { TEXT("Walk_Wounded"), TEXT("Walk_Belly"), TEXT("Run_Fast") },         { TEXT("Snatch"), TEXT("Overhead"), TEXT("High"), TEXT("Lunge") });
        Add(TEXT("Husk3"),           TEXT("Wait_Weary"),   { TEXT("Walk_Slow"), TEXT("Walk_Limp") },                 TEXT("*Idle"),         { TEXT("Walk_Arms"), TEXT("Walk_Stumble"), TEXT("Run_Mad") },           { TEXT("Swipe"), TEXT("Low"), TEXT("Headbutt"), TEXT("Lunge") });
        // the one that learns: somebody taught it how to stand, once
        {   FAHManners& M = Add(TEXT("Operator"), TEXT("Wait_Sentry"), { TEXT("Walk_Slow"), TEXT("Walk_Plain") },   TEXT("Wait_Sentry"),   { TEXT("Walk_Sneak"), TEXT("Walk_Limp"), TEXT("Run_Guard") },          { TEXT("Straight"), TEXT("Low"), TEXT("Kick"), TEXT("High"), TEXT("Lunge") }); M.bEitherWay = false; }
        // on its hands and feet
        Add(TEXT("Crawler"),         TEXT("=Fours_Knuckle"), { TEXT("Fours_Knuckle") },                             TEXT("=Fours_Lope"),   { TEXT("Fours_Knuckle"), TEXT("Fours_Lope") },                        { TEXT("Leap"), TEXT("Snatch") });
        // the quarters
        Add(TEXT("ThirdHand"),       TEXT("Wait_Old"),     { TEXT("Walk_Slow"), TEXT("Walk_Belly") },                TEXT("Wait_Weary"),    { TEXT("Walk_Arms"), TEXT("Walk_Limp"), TEXT("*Run") },                 { TEXT("Snatch"), TEXT("Swipe"), TEXT("Lunge") });
        Add(TEXT("TwoSleepers"),     TEXT("Wait_Old"),     { TEXT("Walk_Old"), TEXT("Walk_Heavy") },                 TEXT("Wait_Old"),      { TEXT("Walk_Old"), TEXT("Walk_Heavy"), TEXT("Walk_Limp") },            { TEXT("Overhead"), TEXT("Slam") });
        Add(TEXT("CrookedArm"),      TEXT("Wait_Old"),     { TEXT("Walk_Old"), TEXT("Walk_Limp") },                  TEXT("Wait_Weary"),    { TEXT("Walk_DragLeg"), TEXT("Walk_Limp"), TEXT("*Run") },              { TEXT("Crook"), TEXT("Swipe") });
        Add(TEXT("Lodger"),          TEXT("Wait_Cat"),     { TEXT("Walk_Creep"), TEXT("Walk_Sneak") },               TEXT("Wait_Cat"),      { TEXT("Walk_Creep"), TEXT("Walk_Sneak"), TEXT("Run_Mad") },            { TEXT("Throat"), TEXT("Drag"), TEXT("Snatch") });
        Add(TEXT("Extra"),           TEXT("Wait_Still"),   { TEXT("Walk_Plain") },                                   TEXT("Wait_Beast"),    { TEXT("Walk_Sneak"), TEXT("Run_Mad") },                               { TEXT("Leap"), TEXT("Swipe"), TEXT("Lunge") });
        Add(TEXT("Drowned"),         TEXT("*Idle"),        { TEXT("Walk_Slow"), TEXT("Walk_Plain") },                TEXT("Wait_Weary"),    { TEXT("Walk_Arms"), TEXT("Walk_Limp"), TEXT("*Run") },                 { TEXT("Drag"), TEXT("Overhead") });
        Add(TEXT("Red_or_Blue"),     TEXT("Wait_Still"),   { TEXT("Walk_Plain") },                                   TEXT("Wait_Still"),    { TEXT("Walk_Creep"), TEXT("Walk_Plain"), TEXT("Run_Fast") },           { TEXT("Straight"), TEXT("Snatch"), TEXT("Lunge") });
        Add(TEXT("Knocker"),         TEXT("Wait_Old"),     { TEXT("Walk_Old"), TEXT("Walk_Plain"), TEXT("Run_Jog") }, TEXT("Wait_Old"),    { TEXT("Walk_Old"), TEXT("Walk_Plain"), TEXT("Run_Jog") },              {});
        // the farm
        {   FAHManners& M = Add(TEXT("Starved"), TEXT("Wait_Weary"), { TEXT("Walk_Slow"), TEXT("Walk_Belly") },      TEXT("Wait_Beast"),    { TEXT("Fours_Knuckle"), TEXT("Fours_Lope") },                         { TEXT("Leap"), TEXT("Swipe"), TEXT("Headbutt") }); M.Breath = 3.2f; }
        {   FAHManners& M = Add(TEXT("Bloom"), TEXT("Wait_Beast"), { TEXT("Walk_Heavy"), TEXT("Walk_Bear") },        TEXT("Wait_Beast"),    { TEXT("Walk_Heavy"), TEXT("Walk_Bear") },                             { TEXT("Slam"), TEXT("Swipe") }); M.Breath = 4.f; }
        {   FAHManners& M = Add(TEXT("Redcap"), TEXT("Wait_Sentry"), { TEXT("Walk_March") },                          TEXT("Wait_Sentry"),   { TEXT("Walk_March"), TEXT("Run_Fast"), TEXT("Run_Guard") },           { TEXT("Boots"), TEXT("Cleaver") }); M.bEitherWay = false; }
        // the archive
        {   FAHManners& M = Add(TEXT("Rawhead"), TEXT("Wait_Drunk"), { TEXT("Walk_DragLeg"), TEXT("Walk_Stumble") }, TEXT("Wait_Weary"),    { TEXT("Walk_Wounded"), TEXT("Walk_Stumble") },                        { TEXT("Hook"), TEXT("Overhead") }); M.Breath = 2.8f; M.bEitherWay = false; }
        {   FAHManners& M = Add(TEXT("Caller"), TEXT("Wait_Beast"), { TEXT("Walk_Beast") },                          TEXT("Wait_Beast"),    { TEXT("Walk_Beast"), TEXT("Walk_Limp"), TEXT("Run_Jog") },            { TEXT("Headbutt"), TEXT("High"), TEXT("Lunge") }); M.Watch = 1.f; }
        Add(TEXT("Borrowed"),        TEXT("Wait_Still"),   { TEXT("Walk_Plain"), TEXT("Run_Jog") },                  TEXT("Wait_Drunk"),    { TEXT("Walk_Stumble"), TEXT("Run_Mad") },                             { TEXT("Straight"), TEXT("Low"), TEXT("Lunge") });
        // lockdown
        {   FAHManners& M = Add(TEXT("Warden"), TEXT("Wait_Sentry"), { TEXT("Walk_Sneak"), TEXT("Walk_Swagger") },   TEXT("Wait_Sentry"),   { TEXT("Walk_Sneak"), TEXT("Walk_Limp"), TEXT("Run_Guard") },          { TEXT("Baton"), TEXT("Hold"), TEXT("Straight"), TEXT("Low"), TEXT("Kick") }); M.bEitherWay = false; }
        {   FAHManners& M = Add(TEXT("Looker"), TEXT("Wait_Still"), { TEXT("Walk_Slow"), TEXT("Walk_Plain") },       TEXT("Wait_Still"),    { TEXT("Walk_Arms"), TEXT("Walk_Plain"), TEXT("Run_Fast") },           { TEXT("Grope") }); M.Watch = 1.f; M.Breath = 0.8f; }
        {   FAHManners& M = Add(TEXT("Visitor"), TEXT("Wait_Still"), { TEXT("Walk_Plain") },                          TEXT("Wait_Still"),    { TEXT("Walk_Back"), TEXT("Walk_Plain"), TEXT("Run_Fast") },           { TEXT("Shake"), TEXT("Overhead") }); M.Watch = 1.f; M.Breath = 0.f; M.bEitherWay = false; }
        return All;
    }
}

const FAHManners* AHMoves::Manners(FName Who, int32 Seed)
{
    static const TArray<FAHManners> All = AHMovesLocal::MakeManners();
    if (Who == TEXT("Husk"))
    {
        Who = FName(*FString::Printf(TEXT("Husk%d"), FMath::Abs(Seed) % 4));
    }
    for (const FAHManners& M : All)
    {
        if (Who == M.Who) return &M;
    }
    return nullptr;
}

const FAHSwing* AHMoves::Swing(FName Name)
{
    static const TArray<FAHSwing> All = AHMovesLocal::MakeSwings();
    for (const FAHSwing& S : All)
    {
        if (Name == S.Name) return &S;
    }
    return nullptr;
}
