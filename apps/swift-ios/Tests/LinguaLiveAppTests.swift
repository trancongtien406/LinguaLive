import XCTest
@testable import LinguaLiveApp

@MainActor
final class LinguaLiveAppTests: XCTestCase {
    func testAll27ScreensRegistered() {
        XCTAssertEqual(LLRoute.allCases.count, 27)
    }

    func testNativeCoreIntegrationViaCAbi() {
        let store = LinguaLiveStore()
        XCTAssertGreaterThan(store.deviceCaps.total_ram_bytes, 0)
        XCTAssertGreaterThan(store.deviceCaps.cpu_physical_cores, 0)

        store.startLiveSession()
        XCTAssertTrue(store.isListening)
        store.togglePause()
        XCTAssertTrue(store.isPaused)
        store.togglePause()
        XCTAssertTrue(store.isListening)
        store.stopLiveSession()
        XCTAssertFalse(store.isListening)

        XCTAssertTrue(store.upsertKnowledge(id: "sw-1", category: "faq", title: "Offline", content: "LinguaLive works 100% offline."))
        let hits = store.searchKnowledge(query: "Offline")
        XCTAssertTrue(hits.contains("LinguaLive works 100% offline."))

        // Consent guard must reject unauthorized voice cloning
        XCTAssertTrue(store.testConsentGuardRejected())
    }
}
