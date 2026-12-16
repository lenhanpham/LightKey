import Foundation
import Security

/// The user's own OpenAI API key for voice input, in the app's Keychain. Only the app uses it: the keyboard never
/// sees it and never talks to OpenAI.
enum OpenAIKey {
    private static let service = "com.devuap.lightkey.openai"
    private static let account = "api-key"

    static func load() -> String? {
        let q: [String: Any] = [kSecClass as String: kSecClassGenericPassword, kSecAttrService as String: service,
                                kSecAttrAccount as String: account, kSecReturnData as String: true]
        var out: AnyObject?
        guard SecItemCopyMatching(q as CFDictionary, &out) == errSecSuccess, let d = out as? Data,
              let k = String(data: d, encoding: .utf8), !k.isEmpty else { return nil }
        return k
    }

    /// Saves the key (trimmed); nil or empty deletes it.
    static func save(_ key: String?) {
        let base: [String: Any] = [kSecClass as String: kSecClassGenericPassword, kSecAttrService as String: service, kSecAttrAccount as String: account]
        SecItemDelete(base as CFDictionary)
        guard let k = key?.trimmingCharacters(in: .whitespacesAndNewlines), !k.isEmpty else { return }
        var add = base
        add[kSecValueData as String] = Data(k.utf8)
        add[kSecAttrAccessible as String] = kSecAttrAccessibleAfterFirstUnlockThisDeviceOnly   // works in the background
        SecItemAdd(add as CFDictionary, nil)
    }

    enum Check: Equatable { case ok, bad, offline }

    /// Asks OpenAI whether the key works (the models list: free, nothing is used).
    static func check(_ key: String) async -> Check {
        var r = URLRequest(url: URL(string: "https://api.openai.com/v1/models")!)
        r.setValue("Bearer \(key.trimmingCharacters(in: .whitespacesAndNewlines))", forHTTPHeaderField: "Authorization")
        r.timeoutInterval = 15
        guard let (_, resp) = try? await URLSession.shared.data(for: r), let http = resp as? HTTPURLResponse else { return .offline }
        switch http.statusCode {
        case 200: return .ok
        case 401, 403: return .bad
        default: return .offline
        }
    }

    /// "sk-…abcd": enough to recognise a saved key without showing it.
    static func masked(_ key: String) -> String {
        guard key.count > 12 else { return String(repeating: "•", count: key.count) }
        return String(key.prefix(3)) + "…" + String(key.suffix(4))
    }
}
