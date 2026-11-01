// Copyright Diego Merayo Merayo. All Rights Reserved

#include "Misc/AutomationTest.h"

#include "DFSimPlayerId.h"
#include "DFSimRelay.h"
#include "DFSimSeatLedger.h"

#if WITH_DEV_AUTOMATION_TESTS

#define DFSIM_SEAT_TEST_FLAGS (EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDFSimSeatLedgerTest, "DFSim.Runtime.Seats.Ledger", DFSIM_SEAT_TEST_FLAGS)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDFSimSeatIdentityTest, "DFSim.Runtime.Seats.Identity", DFSIM_SEAT_TEST_FLAGS)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDFSimSeatRelayTest, "DFSim.Runtime.Seats.RelayJoin", DFSIM_SEAT_TEST_FLAGS)

namespace
{
	// The way the subsystem uses the ledger: pick a seat, seat the player there, and keep the seat for them
	struct FFakeGame
	{
		explicit FFakeGame(int32 Seats) : Ledger(Seats), Occupied(false, Seats) { Occupied[0] = true; }

		FDFSimSeatLedger::FAssignment Connect(const FString& Id)
		{
			const FDFSimSeatLedger::FAssignment Assignment = Ledger.Assign(Id, [this](int32 Seat) { return Occupied[Seat]; });
			if (Assignment.Seat != INDEX_NONE)
			{
				Occupied[Assignment.Seat] = true;
				Ledger.Claim(Assignment.Seat, Id);
			}
			return Assignment;
		}

		void Leave(int32 Seat) { Occupied[Seat] = false; }

		FDFSimSeatLedger Ledger;
		TBitArray<> Occupied;
	};

	struct FNullPort : IDFSimRelayPort
	{
		virtual void Deliver(uint16 From, TConstArrayView<uint8> Message) override {}
	};
} // namespace

bool FDFSimSeatLedgerTest::RunTest(const FString& Parameters)
{
	// New players take the lowest free seat, one after another, until the game is full
	{
		FFakeGame Game(4);
		TestEqual(TEXT("A is first after the host"), Game.Connect(TEXT("a")).Seat, 1);
		TestEqual(TEXT("B is next"), Game.Connect(TEXT("b")).Seat, 2);
		const FDFSimSeatLedger::FAssignment C = Game.Connect(TEXT("c"));
		TestEqual(TEXT("C takes the last"), C.Seat, 3);
		TestFalse(TEXT("A new player is not returning"), C.bReturning);
		TestEqual(TEXT("Nobody fits in a full game"), Game.Connect(TEXT("d")).Seat, int32(INDEX_NONE));
		TestEqual(TEXT("Three seats are kept"), Game.Ledger.NumKept(), 3);
	}

	// A seat is kept for the player who left: they get it back and nobody else is given it, even when it is the lowest free one
	{
		FFakeGame Game(4);
		(void)Game.Connect(TEXT("a"));
		(void)Game.Connect(TEXT("b"));
		(void)Game.Connect(TEXT("c"));
		Game.Leave(1);
		TestTrue(TEXT("Their seat is empty"), !Game.Occupied[1]);
		TestEqual(TEXT("A newcomer does not get it"), Game.Connect(TEXT("d")).Seat, int32(INDEX_NONE));
		TestEqual(TEXT("An anonymous player does not either"), Game.Connect(FString()).Seat, int32(INDEX_NONE));
		const FDFSimSeatLedger::FAssignment Back = Game.Connect(TEXT("a"));
		TestEqual(TEXT("The player who left gets it back"), Back.Seat, 1);
		TestTrue(TEXT("It is a return"), Back.bReturning);
	}

	// A newcomer takes a free seat past the kept ones
	{
		FFakeGame Game(5);
		(void)Game.Connect(TEXT("a"));
		(void)Game.Connect(TEXT("b"));
		Game.Leave(1);
		TestEqual(TEXT("A newcomer skips the kept seat"), Game.Connect(TEXT("c")).Seat, 3);
		TestEqual(TEXT("And the next one the next free"), Game.Connect(TEXT("d")).Seat, 4);
	}

	// Releasing a seat makes it free for anybody, and it is no longer the player's
	{
		FFakeGame Game(3);
		(void)Game.Connect(TEXT("a"));
		(void)Game.Connect(TEXT("b"));
		Game.Leave(1);
		TestTrue(TEXT("Released"), Game.Ledger.Release(1));
		TestFalse(TEXT("Not kept any more"), Game.Ledger.IsKept(1));
		TestFalse(TEXT("Releasing it twice does nothing"), Game.Ledger.Release(1));
		TestFalse(TEXT("Nor a seat nobody kept"), Game.Ledger.Release(0));
		TestFalse(TEXT("Nor one that does not exist"), Game.Ledger.Release(9));
		const FDFSimSeatLedger::FAssignment NewPlayer = Game.Connect(TEXT("c"));
		TestEqual(TEXT("A newcomer takes it"), NewPlayer.Seat, 1);
		TestFalse(TEXT("As a new player"), NewPlayer.bReturning);
		Game.Leave(1);
		TestEqual(TEXT("The one who had it before is a newcomer now"), Game.Connect(TEXT("a")).Seat, int32(INDEX_NONE));
	}

	// A player whose seat is occupied (their old connection is still there) is still given it, for the caller to replace the old one
	{
		FFakeGame Game(3);
		(void)Game.Connect(TEXT("a"));
		const FDFSimSeatLedger::FAssignment Again = Game.Ledger.Assign(TEXT("a"), [&Game](int32 Seat) { return Game.Occupied[Seat]; });
		TestEqual(TEXT("Their own seat"), Again.Seat, 1);
		TestTrue(TEXT("As a return"), Again.bReturning);
	}

	// Anonymous players take what is free and keep nothing
	{
		FFakeGame Game(3);
		TestEqual(TEXT("Takes the lowest free"), Game.Connect(FString()).Seat, 1);
		TestEqual(TEXT("Keeps nothing"), Game.Ledger.NumKept(), 0);
		Game.Leave(1);
		TestEqual(TEXT("The seat is free for the next one"), Game.Connect(TEXT("a")).Seat, 1);
		TestEqual(TEXT("An empty id has no seat"), Game.Ledger.FindSeatOf(FString()), int32(INDEX_NONE));
	}

	// A player keeps one seat: claiming another gives up the first
	{
		FDFSimSeatLedger Ledger(4);
		Ledger.Claim(1, TEXT("a"));
		Ledger.Claim(2, TEXT("a"));
		TestEqual(TEXT("The newest seat is theirs"), Ledger.FindSeatOf(TEXT("a")), 2);
		TestFalse(TEXT("The older one is not kept"), Ledger.IsKept(1));
		Ledger.Claim(9, TEXT("b"));
		Ledger.Claim(-1, TEXT("b"));
		TestEqual(TEXT("Seats that do not exist are not claimed"), Ledger.FindSeatOf(TEXT("b")), int32(INDEX_NONE));
		TestEqual(TEXT("One seat kept in all"), Ledger.NumKept(), 1);
	}
	return true;
}

bool FDFSimSeatIdentityTest::RunTest(const FString& Parameters)
{
	using namespace DFSimIdentity;

	// What a peer may send as its id
	TestTrue(TEXT("Letters, digits, dash and underscore"), IsValidId(TEXT("Player-01_b")));
	TestTrue(TEXT("A guid without dashes"), IsValidId(TEXT("0123456789abcdef0123456789ABCDEF")));
	TestFalse(TEXT("Empty"), IsValidId(FString()));
	TestFalse(TEXT("A space"), IsValidId(TEXT("a b")));
	TestFalse(TEXT("Something that would start another option"), IsValidId(TEXT("a?Name=b")));
	TestFalse(TEXT("A slash"), IsValidId(TEXT("a/b")));
	TestTrue(TEXT("As long as allowed"), IsValidId(FString::ChrN(MaxLength, TEXT('x'))));
	TestFalse(TEXT("One longer"), IsValidId(FString::ChrN(MaxLength + 1, TEXT('x'))));

	// The id goes out in the login URL and comes back from the one the host received
	const FString Url = MakeJoinURL(TEXT("127.0.0.1:7777"), TEXT("abc-1"));
	TestEqual(TEXT("The URL"), Url, FString(TEXT("127.0.0.1:7777?DFSimId=abc-1")));
	TestEqual(TEXT("Read back"), IdFromURL(Url), FString(TEXT("abc-1")));
	TestEqual(TEXT("Among the engine's own options"), IdFromURL(TEXT("127.0.0.1:7777?Name=Bob?DFSimId=xyz?SplitscreenCount=1")), FString(TEXT("xyz")));
	TestEqual(TEXT("The first one counts"), IdFromURL(TEXT("host?DFSimId=first?DFSimId=second")), FString(TEXT("first")));
	TestEqual(TEXT("No options"), IdFromURL(TEXT("127.0.0.1:7777")), FString());
	TestEqual(TEXT("Other options only"), IdFromURL(TEXT("127.0.0.1:7777?Name=Bob")), FString());
	TestEqual(TEXT("An empty id"), IdFromURL(TEXT("host?DFSimId=")), FString());
	TestEqual(TEXT("An id that is not acceptable"), IdFromURL(TEXT("host?DFSimId=a/b")), FString());
	TestEqual(TEXT("An id that is too long"), IdFromURL(MakeJoinURL(TEXT("host"), FString::ChrN(MaxLength + 1, TEXT('x')))), FString());
	return true;
}

bool FDFSimSeatRelayTest::RunTest(const FString& Parameters)
{
	// A peer can be seated in a given seat, as long as it is empty
	FNullPort Ports[4];
	FDFSimRelay Relay(3);
	TestEqual(TEXT("Seat 2 first"), Relay.Join(Ports[0], 2), 2);
	TestTrue(TEXT("It is occupied"), Relay.IsOccupied(2));
	TestFalse(TEXT("The others are not"), Relay.IsOccupied(0) || Relay.IsOccupied(1));
	TestEqual(TEXT("It is not given twice"), Relay.Join(Ports[1], 2), int32(INDEX_NONE));
	TestEqual(TEXT("Nor a seat that does not exist"), Relay.Join(Ports[1], 3), int32(INDEX_NONE));
	TestEqual(TEXT("Nor a negative one"), Relay.Join(Ports[1], -1), int32(INDEX_NONE));
	TestEqual(TEXT("The lowest empty is still the lowest empty"), Relay.Join(Ports[1]), 0);
	TestEqual(TEXT("A given seat among them"), Relay.Join(Ports[2], 1), 1);
	TestTrue(TEXT("Full"), Relay.IsFull());
	Relay.Leave(1);
	TestEqual(TEXT("A seat left is free to be given again"), Relay.Join(Ports[3], 1), 1);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
