import SwiftUI

public struct LinguaLiveMainAppView: View {
    @StateObject private var store = LinguaLiveStore()

    public init() {}

    public var body: some View {
        LinguaLiveRootView(store: store)
    }
}
