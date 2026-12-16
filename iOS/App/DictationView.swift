import SwiftUI
import UIKit

/// What the app shows when the keyboard's mic opened it (lightkey://dictate): it's listening, what it hears, and how to
/// get back to the app being typed in (iOS's ◀ at the top left).
struct DictationScreen: View {
    @ObservedObject var service = DictationService.shared
    @Environment(\.dismiss) private var dismiss
    @State private var key = ""
    @State private var checking = false
    @State private var keyError: LocalizedStringKey?

    var body: some View {
        NavigationStack {
            VStack(spacing: 20) {
                content
                Spacer(minLength: 0)
            }
            .padding(20)
            .frame(maxWidth: 560)
            .frame(maxWidth: .infinity)
            .toolbar {
                ToolbarItem(placement: .topBarTrailing) { Button("Đóng") { dismiss() } }
            }
            .navigationTitle("Nhập bằng giọng nói")
            .navigationBarTitleDisplayMode(.inline)
        }
        .tint(Color.brand)
    }

    @ViewBuilder private var content: some View {
        let s = service.state
        switch s.phase {
        case .failed where s.failure == .noKey:
            keyForm
        case .failed where s.failure == .noMic:
            Label("LightKey cần dùng micro", systemImage: "mic.slash").font(.title3.weight(.semibold))
            Text("Bật Micro cho LightKey trong Cài đặt, rồi chạm micro trên bàn phím lần nữa.").foregroundStyle(.secondary).multilineTextAlignment(.center)
            Button("Mở Cài đặt") { KeyboardStatus.openSettings() }.buttonStyle(.borderedProminent)
        case .failed:
            Label("Chưa nghe được", systemImage: "exclamationmark.triangle").font(.title3.weight(.semibold))
            Text(DictationText.failure(s.failure, detail: s.detail)).foregroundStyle(.secondary).multilineTextAlignment(.center)
            Button("Thử lại") { service.begin() }.buttonStyle(.borderedProminent)
        case .connecting, .listening, .finishing:
            listening(s)
        case .done, .idle:
            ready(s)
        }
    }

    /// Listening: the way back first (that's what to do now), then the live text.
    private func listening(_ s: Dictation.State) -> some View {
        VStack(spacing: 18) {
            BackHint()
            LevelMeter(level: s.level, active: s.phase == .listening)
                .frame(height: 44)
            ScrollView {
                Text(s.text.isEmpty ? (s.phase == .connecting ? String(localized: "Đang kết nối…") : String(localized: "Hãy nói…")) : s.text)
                    .font(.title3)
                    .foregroundStyle(s.text.isEmpty ? .secondary : .primary)
                    .frame(maxWidth: .infinity, alignment: .leading)
            }
            .frame(maxHeight: 220)
            HStack(spacing: 12) {
                Button(role: .cancel) { service.cancel() } label: { Text("Huỷ").frame(maxWidth: .infinity) }
                    .buttonStyle(.bordered)
                Button { service.stop() } label: { Text(s.phase == .finishing ? "Đang hoàn tất…" : "Xong").frame(maxWidth: .infinity) }
                    .buttonStyle(.borderedProminent)
                    .disabled(s.phase == .finishing)
            }
            .controlSize(.large)
        }
    }

    /// Between dictations: the microphone stays ready for a few minutes.
    private func ready(_ s: Dictation.State) -> some View {
        VStack(spacing: 16) {
            if s.phase == .done, !s.text.isEmpty {
                Text(s.text).font(.title3).frame(maxWidth: .infinity, alignment: .leading)
                    .padding().background(RoundedRectangle(cornerRadius: 14).fill(Color(.secondarySystemBackground)))
                Button { UIPasteboard.general.string = s.text } label: { Label("Sao chép", systemImage: "doc.on.doc") }
            }
            if service.armed {
                BackHint(done: s.phase == .done && !s.text.isEmpty)
                Text("Micro sẵn sàng tới \(service.armedUntil.formatted(date: .omitted, time: .shortened)). Chạm micro trên bàn phím để nói tiếp, không cần mở lại LightKey.")
                    .font(.callout).foregroundStyle(.secondary).multilineTextAlignment(.center)
                Button("Tắt micro", role: .destructive) { service.disarm() }
            } else {
                Text("Micro đã tắt. Chạm micro trên bàn phím để nói.").foregroundStyle(.secondary)
            }
        }
    }

    private var keyForm: some View {
        VStack(alignment: .leading, spacing: 12) {
            Label("Thêm khoá OpenAI", systemImage: "key").font(.title3.weight(.semibold))
            Text("LightKey dùng khoá OpenAI API của bạn để chuyển giọng nói thành chữ. Tạo khoá tại platform.openai.com › API keys.")
                .foregroundStyle(.secondary)
            SecureField("sk-…", text: $key)
                .textContentType(.password).autocorrectionDisabled().textInputAutocapitalization(.never)
                .disabled(checking)
                .padding(12).background(RoundedRectangle(cornerRadius: 10).fill(Color(.secondarySystemBackground)))
            if let keyError { Text(keyError).font(.footnote).foregroundStyle(.red) }
            Button {
                Task {
                    let k = key   // the key that gets checked is the one saved
                    checking = true; keyError = nil
                    let r = await OpenAIKey.check(k)
                    checking = false
                    switch r {
                    case .ok: OpenAIKey.save(k); key = ""; service.begin()   // the microphone may have gone off meanwhile
                    case .bad: keyError = "Khoá không đúng. Kiểm tra lại rồi dán lần nữa."
                    case .offline: keyError = "Không kết nối được OpenAI. Kiểm tra mạng rồi thử lại."
                    }
                }
            } label: {
                HStack { if checking { ProgressView() }; Text("Lưu và bắt đầu nói") }.frame(maxWidth: .infinity)
            }
            .buttonStyle(.borderedProminent).controlSize(.large)
            .disabled(key.trimmingCharacters(in: .whitespaces).isEmpty || checking)
        }
    }
}

/// iOS puts "◀ <app>" at the top left after an app opens another: that's the way back.
private struct BackHint: View {
    /// Finished: the text goes in when the keyboard is back, and nothing is listening any more.
    var done = false
    var body: some View {
        HStack(alignment: .top, spacing: 10) {
            Image(systemName: "arrow.up.left").font(.title2.weight(.semibold)).foregroundStyle(Color.brand)
            Text(done ? String(localized: "Chạm ◀ ở góc trên bên trái để quay lại ứng dụng bạn đang gõ. Chữ sẽ được nhập vào chỗ bạn đang gõ.")
                      : String(localized: "Chạm ◀ ở góc trên bên trái để quay lại ứng dụng bạn đang gõ. LightKey vẫn nghe, chữ hiện trên bàn phím."))
                .font(.callout)
                .frame(maxWidth: .infinity, alignment: .leading)
        }
        .padding(14)
        .background(RoundedRectangle(cornerRadius: 14).fill(Color.brand.opacity(0.10)))
    }
}

/// Bars that move with the microphone's level.
struct LevelMeter: View {
    var level: Float
    var active: Bool
    @State private var history: [Float] = Array(repeating: 0, count: 28)
    var body: some View {
        HStack(alignment: .center, spacing: 3) {
            ForEach(history.indices, id: \.self) { i in
                Capsule().fill(Color.brand.opacity(active ? 0.9 : 0.35))
                    .frame(width: 4, height: max(4, CGFloat(history[i]) * 44))
            }
        }
        .animation(.easeOut(duration: 0.1), value: history)
        .onChange(of: level) { _, l in history = Array(history.dropFirst()) + [l] }
    }
}

/// Settings › Voice input: the mic on the keyboard and the user's OpenAI key.
struct DictationSettings: View {
    @AppStorage(VKSettings.Key.dictation, store: VKSettings.defaults) private var on = false
    @ObservedObject var service = DictationService.shared
    @State private var saved = OpenAIKey.load()
    @State private var key = ""
    @State private var checking = false
    @State private var note: LocalizedStringKey?

    var body: some View {
        Section {
            Toggle(isOn: $on) { Tip("Nhập bằng giọng nói", "Nút micro trên thanh gợi ý của bàn phím. Lần đầu, LightKey mở ứng dụng để bật micro (iOS chỉ cho ứng dụng bật micro khi đang mở); bạn chạm ◀ để quay lại và nói. Sau đó micro sẵn sàng 5 phút, không cần mở lại. Cần Truy cập đầy đủ. Âm thanh chỉ được gửi tới OpenAI, bằng khoá của bạn, từ lúc bạn chạm micro tới lúc bấm Xong.") }
            if on {
                if let saved {
                    LabeledContent("Khoá OpenAI", value: OpenAIKey.masked(saved))
                    Button("Xoá khoá", role: .destructive) { OpenAIKey.save(nil); self.saved = nil; note = nil }
                } else {
                    SecureField("Khoá OpenAI API (sk-…)", text: $key)
                        .textContentType(.password).autocorrectionDisabled().textInputAutocapitalization(.never)
                        .disabled(checking)
                    Button {
                        Task {
                            let k = key
                            checking = true; note = nil
                            let r = await OpenAIKey.check(k)
                            checking = false
                            switch r {
                            case .ok: OpenAIKey.save(k); saved = OpenAIKey.load(); key = ""; note = "Đã lưu khoá."
                            case .bad: note = "Khoá không đúng. Kiểm tra lại rồi dán lần nữa."
                            case .offline: note = "Không kết nối được OpenAI. Kiểm tra mạng rồi thử lại."
                            }
                        }
                    } label: { HStack { Text("Lưu khoá"); if checking { Spacer(); ProgressView() } } }
                    .disabled(key.trimmingCharacters(in: .whitespaces).isEmpty || checking)
                }
                if service.armed {
                    HStack {
                        Label("Micro đang sẵn sàng", systemImage: "mic.fill").foregroundStyle(Color.brand)
                        Spacer()
                        Button("Tắt") { service.disarm() }
                    }
                }
            }
        } header: {
            Text("Giọng nói")
        } footer: {
            if on {
                VStack(alignment: .leading, spacing: 4) {
                    if let note { Text(note) }
                    Text("Dùng mô hình \(Dictation.model) của OpenAI, khoảng 0,017 USD mỗi phút nói, tính vào tài khoản OpenAI của bạn. Tạo khoá tại platform.openai.com.")
                }
            }
        }
        .onChange(of: on) { _, v in if !v { service.cancel(); service.disarm() } }   // off means off, right away
    }
}
