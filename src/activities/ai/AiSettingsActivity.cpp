#include "AiSettingsActivity.h"

#if CROSSINK_AI

#include <GfxRenderer.h>
#include <I18n.h>
#include <ai_proto.h>

#include <cstdio>

#include "AiKeyPageActivity.h"
#include "BluetoothInput.h"
#include "MappedInputManager.h"
#include "activities/util/OptionSelectionActivity.h"
#include "ai/ai_config.h"
#include "ai/ai_net.h"
#include "ai/ai_provider.h"
#include "ai/ai_setup.h"
#if CROSSINK_TTS
#include "ai/ai_local_voice.h"
#endif
#include "components/TouchHeaderBackButton.h"
#include "components/UITheme.h"
#include "components/UIThemeTokens.h"
#include "components/UiAppHelpers.h"
#include "fontIds.h"

namespace fui = freeink::ui;

namespace {
constexpr fui::ActionId ACTION_ROW = 1;
// The vendors with a key (the custom one: an OpenAI-compatible service, PLAN 106d).
constexpr AiVendor kTextVendors[] = {AiVendor::kGemini, AiVendor::kChatGpt, AiVendor::kClaude, AiVendor::kCustom};
// Who may answer typed questions: those, and xiaozhi where it can (PLAN 105, the Plus).
#if CROSSINK_AI_VOICE
constexpr AiVendor kAnswerVendors[] = {AiVendor::kGemini, AiVendor::kChatGpt, AiVendor::kClaude, AiVendor::kCustom,
                                       AiVendor::kXiaozhi};
#else
constexpr AiVendor kAnswerVendors[] = {AiVendor::kGemini, AiVendor::kChatGpt, AiVendor::kClaude, AiVendor::kCustom};
#endif
std::atomic<int> g_refreshing{0};
bool refreshRunning() { return g_refreshing.load() > 0; }
}  // namespace

struct AiSettingsActivity::Refresh {
  std::atomic<bool> cancel{false};
  std::atomic<bool> done{false};
  std::string result;  // "" when every list came
};

AiSettingsActivity::AiSettingsActivity(GfxRenderer& renderer, MappedInputManager& input, const Mode mode)
    : Activity("AiSettings", renderer, input),
      mode(mode),
      uiTarget(makeUiTarget(renderer)),
      app(uiTarget, uiTarget.deviceContext()) {}

void AiSettingsActivity::onEnter() {
  Activity::onEnter();
  aiPrepare();
  selectedIndex = 0;
  topIndex = 0;
  rebuildRows();
  applySharedUiTheme(app, uiTarget);
  app.on(ACTION_ROW, &AiSettingsActivity::onRowEvent, this);
  app.setScreen(&AiSettingsActivity::listScreen, this);
  requestUpdate();
}

void AiSettingsActivity::onExit() {
  if (refresh) refresh->cancel = true;
  endRefresh();
  Activity::onExit();
}

void AiSettingsActivity::rebuildRows() {
  rows.clear();
  labels.clear();
  subtitles.clear();
  auto add = [this](const RowKind kind, const uint8_t vendor, std::string label, std::string subtitle) {
    rows.push_back({kind, vendor});
    labels.push_back(std::move(label));
    subtitles.push_back(std::move(subtitle));
  };
  const AiConfig& cfg = AiConfig::Get();
  if (mode == Mode::PickVoice) {
    // The assistant: who talks, and its live model (Claude answers with its text model and a borrowed voice).
    const AiVendor voice = cfg.Provider();
    add(RowKind::VoiceVendor, 0, tr(STR_AI_ASSISTANT), AiVendorName(voice));
    if (voice == AiVendor::kGemini || voice == AiVendor::kChatGpt) {
      const std::string model = cfg.VoiceModel(voice);
      add(RowKind::VoiceModel, 0, tr(STR_AI_MODEL), model.empty() ? AiDefaultVoiceModel(voice) : model);
    } else if (voice == AiVendor::kClaude) {
      add(RowKind::Model, static_cast<uint8_t>(AiVendor::kClaude), tr(STR_AI_MODEL), cfg.Model(AiVendor::kClaude));
    }
    add(RowKind::Refresh, 0, tr(STR_AI_REFRESH_MODELS), refreshStatus);
    if (selectedIndex >= static_cast<int>(rows.size())) selectedIndex = static_cast<int>(rows.size()) - 1;
    if (selectedIndex < 0) selectedIndex = 0;
    return;
  }
#if CROSSINK_ASK_AI
  // Ask AI's rows: who answers, its model, reading answers aloud.
  const AiVendor vendor = cfg.TextProvider();
  const bool keyed = vendor != AiVendor::kXiaozhi;
  add(RowKind::Vendor, 0, tr(STR_AI_ANSWERED_BY), AiCanAnswerText(vendor) ? AiVendorName(vendor) : tr(STR_AI_NO_KEY));
  if (keyed) {
    add(RowKind::Model, 0, tr(STR_AI_MODEL), cfg.Model(vendor));
    if (AiTakesEffort(vendor, cfg.Model(vendor))) add(RowKind::Effort, 0, tr(STR_AI_THINKING), AiEffortName(cfg.Effort(vendor)));
  }
  if (mode == Mode::PickText) {
    add(RowKind::Refresh, 0, tr(STR_AI_REFRESH_MODELS), refreshStatus);
    if (selectedIndex >= static_cast<int>(rows.size())) selectedIndex = static_cast<int>(rows.size()) - 1;
    if (selectedIndex < 0) selectedIndex = 0;
    return;
  }
  if (AiCanSpeak()) {
    // Read with the reader's own voices (offline, PLAN 106a) or the answering vendor's; Claude borrows Gemini's or
    // ChatGPT's (a key for one of them is needed).
    const bool serviceVoice = AiSpeakerFor(vendor) != AiVendor::kCount;
#if CROSSINK_TTS
    const bool readerVoice = AiLocalVoice::voicesPresent();
    const bool canVoice = serviceVoice || (readerVoice && cfg.GetAnswerVoice() != AiConfig::AnswerVoice::kService);
    add(RowKind::ReadAloud, 0, tr(STR_AI_READ_ALOUD),
        !cfg.ReadAloud() ? tr(STR_STATE_OFF) : canVoice ? tr(STR_STATE_ON) : tr(STR_AI_NEEDS_KEY_OR_LOCAL));
    const char* voice = tr(STR_AI_VOICE_SERVICE);
    switch (cfg.GetAnswerVoice()) {
      case AiConfig::AnswerVoice::kAuto:
        voice = readerVoice ? tr(STR_AI_VOICE_AUTO_READER) : tr(STR_AI_VOICE_AUTO_SERVICE);
        break;
      case AiConfig::AnswerVoice::kReader:
        voice = tr(STR_AI_VOICE_READER);
        break;
      default:
        break;
    }
    add(RowKind::AnswerVoice, 0, tr(STR_AI_ANSWER_VOICE), voice);
#else
    add(RowKind::ReadAloud, 0, tr(STR_AI_READ_ALOUD),
        !cfg.ReadAloud() ? tr(STR_STATE_OFF) : serviceVoice ? tr(STR_STATE_ON) : tr(STR_AI_NO_VOICE));
#endif
  }
#endif  // CROSSINK_ASK_AI
#if CROSSINK_AI_VOICE
  add(RowKind::VoiceVendor, 0, tr(STR_AI_ASSISTANT), AiVendorName(cfg.Provider()));
#if !CROSSINK_ASK_AI
  {  // without Ask AI the assistant's model sits here, as on the PickVoice page
    const AiVendor voice = cfg.Provider();
    if (voice == AiVendor::kGemini || voice == AiVendor::kChatGpt) {
      const std::string model = cfg.VoiceModel(voice);
      add(RowKind::VoiceModel, 0, tr(STR_AI_MODEL), model.empty() ? AiDefaultVoiceModel(voice) : model);
    } else if (voice == AiVendor::kClaude) {
      add(RowKind::Model, static_cast<uint8_t>(AiVendor::kClaude), tr(STR_AI_MODEL), cfg.Model(AiVendor::kClaude));
    }
  }
#endif
#endif
  const std::string language = cfg.Language();
  add(RowKind::Language, 0, tr(STR_AI_LANGUAGE),
      language.empty() ? tr(STR_AI_LANGUAGE_MENUS) : aiLanguageNameOf(language));
  add(RowKind::AddKeys, 0, tr(STR_AI_ADD_KEYS), "");
#if CROSSINK_ASK_AI  // an OpenAI-compatible service answers Ask AI only
  {
    const std::string url = cfg.CustomUrl();
    add(RowKind::CustomService, 0, tr(STR_AI_CUSTOM_SERVICE), url.empty() ? tr(STR_AI_NOT_SET) : url);
  }
#endif
  for (const AiVendor v : kTextVendors) {
    char label[48];
    std::snprintf(label, sizeof(label), tr(STR_AI_KEY_OF), AiVendorName(v));
    add(RowKind::Key, static_cast<uint8_t>(v), label, cfg.HasKey(v) ? cfg.KeyTail(v) : tr(STR_AI_NO_KEY));
  }
  add(RowKind::Refresh, 0, tr(STR_AI_REFRESH_MODELS), refreshStatus);
  if (selectedIndex >= static_cast<int>(rows.size())) selectedIndex = static_cast<int>(rows.size()) - 1;
  if (selectedIndex < 0) selectedIndex = 0;
}

void AiSettingsActivity::onRowEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<AiSettingsActivity*>(user);
  if (event.value < 0 || event.value >= static_cast<int16_t>(self->rows.size())) return;
  self->selectedIndex = event.value;
  self->app.clearTapFlash();
  self->activate(self->rows[static_cast<size_t>(event.value)]);
  self->requestUpdate();
}

void AiSettingsActivity::pickVendor() {
  std::vector<std::string> options;
  uint8_t current = 0;
  const AiVendor now = AiConfig::Get().TextProvider();
  for (size_t i = 0; i < std::size(kAnswerVendors); ++i) {
    const AiVendor v = kAnswerVendors[i];
    std::string name = v == AiVendor::kCustom && AiConfig::Get().CustomUrl().empty() ? tr(STR_AI_CUSTOM_SERVICE)
                                                                                      : AiVendorName(v);
    if (v == AiVendor::kXiaozhi) {
      name += std::string(" (") + tr(STR_AI_FREE) + ")";
    } else if (!AiConfig::Get().HasKey(v)) {
      name += std::string(" (") + tr(STR_AI_NO_KEY) + ")";
    }
    options.push_back(std::move(name));
    if (v == now) current = static_cast<uint8_t>(i);
  }
  startActivityForResult(std::make_unique<OptionSelectionActivity>(renderer, mappedInput, "AiVendor",
                                                                   StrId::STR_AI_ANSWERED_BY, std::move(options),
                                                                   current, false, true),
                         [this](const ActivityResult& result) {
                           if (!result.isCancelled) {
                             const auto index = std::get<OptionSelectionResult>(result.data).index;
                             if (index < std::size(kAnswerVendors)) {
                               AiConfig::Get().SetTextProvider(kAnswerVendors[index]);
                             }
                           }
                           rebuildRows();
                           requestUpdate();
                         });
}

void AiSettingsActivity::pickVoiceModel() {
  const AiVendor vendor = AiConfig::Get().Provider();
  std::vector<std::string> models = AiConfig::Get().ModelList(vendor, true);
  if (models.empty()) models = AiVoiceModelChoices(vendor);
  std::string current = AiConfig::Get().VoiceModel(vendor);
  if (current.empty()) current = AiDefaultVoiceModel(vendor);
  uint8_t selected = 0;
  bool found = false;
  for (size_t i = 0; i < models.size() && i < 250; ++i) {
    if (models[i] == current) {
      selected = static_cast<uint8_t>(i);
      found = true;
    }
  }
  if (!found) models.insert(models.begin(), current);
  if (models.size() > 250) models.resize(250);
  auto shared = std::make_shared<std::vector<std::string>>(models);
  startActivityForResult(std::make_unique<OptionSelectionActivity>(renderer, mappedInput, "AiVoiceModel",
                                                                   StrId::STR_AI_MODEL, std::move(models), selected,
                                                                   false, true),
                         [this, vendor, shared](const ActivityResult& result) {
                           if (!result.isCancelled) {
                             const auto index = std::get<OptionSelectionResult>(result.data).index;
                             if (index < shared->size()) AiConfig::Get().SetVoiceModel(vendor, (*shared)[index]);
                           }
                           rebuildRows();
                           requestUpdate();
                         });
}

void AiSettingsActivity::pickModel(const AiVendor vendor) {
  std::vector<std::string> models = AiConfig::Get().ModelList(vendor, false);
  if (models.empty()) {
    models = vendor == AiVendor::kCustom ? AiCustomModelChoices(AiConfig::Get().CustomUrl()) : AiModelChoices(vendor);
  }
  const std::string current = AiConfig::Get().Model(vendor);
  uint8_t selected = 0;
  bool found = false;
  for (size_t i = 0; i < models.size() && i < 250; ++i) {
    if (models[i] == current) {
      selected = static_cast<uint8_t>(i);
      found = true;
    }
  }
  if (!found && !current.empty()) {
    models.insert(models.begin(), current);
    selected = 0;
  }
  // An unknown service with no list yet: "Update the model list" first (or type the model on the key page).
  if (models.empty()) return;
  if (models.size() > 250) models.resize(250);
  auto shared = std::make_shared<std::vector<std::string>>(models);
  startActivityForResult(std::make_unique<OptionSelectionActivity>(renderer, mappedInput, "AiModel", StrId::STR_AI_MODEL,
                                                                   std::move(models), selected, false, true),
                         [this, vendor, shared](const ActivityResult& result) {
                           if (!result.isCancelled) {
                             const auto index = std::get<OptionSelectionResult>(result.data).index;
                             if (index < shared->size()) AiConfig::Get().SetModel(vendor, (*shared)[index]);
                           }
                           rebuildRows();
                           requestUpdate();
                         });
}

void AiSettingsActivity::pickVoiceVendor() {
  static constexpr AiVendor kVoiceVendors[] = {AiVendor::kXiaozhi, AiVendor::kGemini, AiVendor::kChatGpt,
                                               AiVendor::kClaude};
  std::vector<std::string> options;
  uint8_t current = 0;
  for (size_t i = 0; i < std::size(kVoiceVendors); ++i) {
    std::string name = AiVendorName(kVoiceVendors[i]);
    if (kVoiceVendors[i] != AiVendor::kXiaozhi && !AiConfig::Get().HasKey(kVoiceVendors[i])) {
      name += std::string(" (") + tr(STR_AI_NO_KEY) + ")";
    }
    options.push_back(std::move(name));
    if (kVoiceVendors[i] == AiConfig::Get().Provider()) current = static_cast<uint8_t>(i);
  }
  startActivityForResult(std::make_unique<OptionSelectionActivity>(renderer, mappedInput, "AiVoiceVendor",
                                                                   StrId::STR_AI_ASSISTANT, std::move(options),
                                                                   current, false, true),
                         [this](const ActivityResult& result) {
                           if (!result.isCancelled) {
                             const auto index = std::get<OptionSelectionResult>(result.data).index;
                             if (index < std::size(kVoiceVendors)) AiConfig::Get().SetProvider(kVoiceVendors[index]);
                           }
                           rebuildRows();
                           requestUpdate();
                         });
}

// The language the assistant is spoken to and answers in: the menus' (the default) or one of the UI languages, for
// someone who reads the menus in one language and talks in another.
void AiSettingsActivity::pickLanguage() {
  std::vector<std::string> options = {tr(STR_AI_LANGUAGE_MENUS)};
  const std::string current = AiConfig::Get().Language();
  uint8_t selected = 0;
  for (int i = 0; i < aiLanguageCount(); ++i) {
    options.push_back(aiLanguageName(i));
    if (current == aiLanguageCode(i)) selected = static_cast<uint8_t>(i + 1);
  }
  startActivityForResult(std::make_unique<OptionSelectionActivity>(renderer, mappedInput, "AiLanguage",
                                                                   StrId::STR_AI_LANGUAGE, std::move(options),
                                                                   selected, false, true),
                         [this](const ActivityResult& result) {
                           if (!result.isCancelled) {
                             const int index = static_cast<int>(std::get<OptionSelectionResult>(result.data).index);
                             AiConfig::Get().SetLanguage(index <= 0 || index > aiLanguageCount()
                                                             ? std::string()
                                                             : std::string(aiLanguageCode(index - 1)));
                             aiPrepare();
                           }
                           rebuildRows();
                           requestUpdate();
                         });
}

// The OpenAI-compatible service (PLAN 106d): one of the presets (Groq, OpenRouter, Cerebras), or none. Another
// address is typed on the key page (Add keys from a phone).
void AiSettingsActivity::pickCustomService() {
  const auto& presets = AiCustomPresets();
  std::vector<std::string> options;
  const std::string url = AiConfig::Get().CustomUrl();
  uint8_t selected = 0xFF;
  for (size_t i = 0; i < presets.size(); ++i) {
    options.push_back(presets[i].name);
    if (url == presets[i].base_url) selected = static_cast<uint8_t>(i);
  }
  if (!url.empty() && selected == 0xFF) {
    options.push_back(url);  // the address typed on the key page
    selected = static_cast<uint8_t>(options.size() - 1);
  }
  const size_t noneIndex = options.size();
  options.push_back(tr(STR_AI_NOT_SET));
  if (url.empty()) selected = static_cast<uint8_t>(noneIndex);
  startActivityForResult(std::make_unique<OptionSelectionActivity>(renderer, mappedInput, "AiCustom",
                                                                   StrId::STR_AI_CUSTOM_SERVICE, std::move(options),
                                                                   selected, false, true),
                         [this, noneIndex](const ActivityResult& result) {
                           if (!result.isCancelled) {
                             const size_t index = std::get<OptionSelectionResult>(result.data).index;
                             const auto& list = AiCustomPresets();
                             if (index < list.size()) {
                               if (AiConfig::Get().CustomUrl() != list[index].base_url) {
                                 AiConfig::Get().SetCustomUrl(list[index].base_url);
                                 AiConfig::Get().SetModel(AiVendor::kCustom, "");  // the preset's first model
                               }
                             } else if (index == noneIndex) {
                               AiConfig::Get().SetCustomUrl("");
                             }
                           }
                           rebuildRows();
                           requestUpdate();
                         });
}

void AiSettingsActivity::askRemoveKey(const uint8_t vendorIndex) {
  const AiVendor vendor = static_cast<AiVendor>(vendorIndex);
  std::vector<std::string> options = {tr(STR_AI_KEEP_KEY), tr(STR_AI_REMOVE_KEY)};
  startActivityForResult(std::make_unique<OptionSelectionActivity>(renderer, mappedInput, "AiKey", StrId::STR_AI,
                                                                   std::move(options), 0xFF, false, true),
                         [this, vendor](const ActivityResult& result) {
                           if (!result.isCancelled && std::get<OptionSelectionResult>(result.data).index == 1) {
                             AiConfig::Get().ClearKey(vendor);
                           }
                           rebuildRows();
                           requestUpdate();
                         });
}

void AiSettingsActivity::startRefresh() {
  if (refresh) return;
  bt::pauseForWifi();
  const std::string why = AiWifiBegin(&refreshWifiStarted);
  if (!why.empty()) {
    refreshStatus = why;
    endRefresh();
    return;
  }
  auto job = std::make_shared<Refresh>();
  ++g_refreshing;
  if (!AiRunTask("ai_models", 24 * 1024, [job] {
        std::string result = AiWifiWait(&job->cancel);
        for (const AiVendor v : kTextVendors) {
          if (!result.empty() || job->cancel.load()) break;
          if (!AiConfig::Get().HasKey(v)) continue;
          const std::string r = AiRefreshModels(v);
          if (!r.empty()) result = r;
        }
        job->result = result;
        job->done = true;
        --g_refreshing;
      })) {
    --g_refreshing;
    refreshStatus = AiText("Not enough memory", "Không đủ bộ nhớ");
    endRefresh();
    return;
  }
  refresh = job;
  refreshStatus = tr(STR_AI_UPDATING);
}

void AiSettingsActivity::endRefresh() {
  refresh.reset();
  if (refreshWifiStarted) AiWifiDown();
  refreshWifiStarted = false;
  bt::resumeAfterWifi(&refreshRunning);
  AiConfig::Get().Flush();  // the lists the task kept for the app's task to write
}

void AiSettingsActivity::activate(const Row& row) {
  switch (row.kind) {
    case RowKind::Vendor:
      pickVendor();
      return;
    case RowKind::Model:
#if CROSSINK_ASK_AI
      pickModel(mode == Mode::PickVoice ? AiVendor::kClaude : AiConfig::Get().TextProvider());
#else
      pickModel(AiVendor::kClaude);  // only the assistant's Claude model is listed without Ask AI
#endif
      return;
    case RowKind::VoiceModel:
      pickVoiceModel();
      return;
    case RowKind::Effort: {
      const AiVendor vendor = AiConfig::Get().TextProvider();
      const int next = (static_cast<int>(AiConfig::Get().Effort(vendor)) + 1) % static_cast<int>(AiEffort::kCount);
      AiConfig::Get().SetEffort(vendor, static_cast<AiEffort>(next));
      break;
    }
    case RowKind::ReadAloud:
      AiConfig::Get().SetReadAloud(!AiConfig::Get().ReadAloud());
      break;
    case RowKind::AnswerVoice: {
      const int next = (static_cast<int>(AiConfig::Get().GetAnswerVoice()) + 1) %
                       static_cast<int>(AiConfig::AnswerVoice::kCount);
      AiConfig::Get().SetAnswerVoice(static_cast<AiConfig::AnswerVoice>(next));
      break;
    }
    case RowKind::CustomService:
      pickCustomService();
      return;
    case RowKind::VoiceVendor:
      pickVoiceVendor();
      return;
    case RowKind::Language:
      pickLanguage();
      return;
    case RowKind::AddKeys:
      startActivityForResult(std::make_unique<AiKeyPageActivity>(renderer, mappedInput),
                             [this](const ActivityResult&) {
                               rebuildRows();
                               requestUpdate();
                             });
      return;
    case RowKind::Key:
      if (AiConfig::Get().HasKey(static_cast<AiVendor>(row.vendor))) askRemoveKey(row.vendor);
      return;
    case RowKind::Refresh:
      startRefresh();
      break;
  }
  rebuildRows();
}

void AiSettingsActivity::loop() {
  if (refresh && refresh->done.load()) {
    refreshStatus = refresh->result.empty() ? tr(STR_AI_UPDATED) : refresh->result;
    endRefresh();
    rebuildRows();
    requestUpdate();
  }
  if (TouchHeaderBackButton::wasTapped(mappedInput, renderer) ||
      mappedInput.wasPressed(MappedInputManager::Button::Back)) {
    finish();
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    if (selectedIndex < static_cast<int>(rows.size())) activate(rows[static_cast<size_t>(selectedIndex)]);
    requestUpdate();
    return;
  }
  if (uiReady) {
    const fui::InputSnapshot snap = touchSnapshotFrom(mappedInput);
    if (snap.touchPressed || snap.touchReleased) {
      const auto event = app.route(snap);
      if (app.invalidated()) requestUpdate();
      if (event) return;
    }
  }
  const int itemCount = static_cast<int>(rows.size());
  if (itemCount > 0) {
    const auto moveSelection = [this, itemCount](const int index) {
      selectedIndex = index;
      topIndex = followListSelection(selectedIndex, topIndex, visibleRows, itemCount);
      requestUpdate();
    };
    buttonNavigator.onNext(
        [this, itemCount, &moveSelection] { moveSelection(ButtonNavigator::nextIndex(selectedIndex, itemCount)); });
    buttonNavigator.onPrevious(
        [this, itemCount, &moveSelection] { moveSelection(ButtonNavigator::previousIndex(selectedIndex, itemCount)); });
  }
}

void AiSettingsActivity::listScreen(UiApp::ScreenType& screen, void* user) {
  static_cast<AiSettingsActivity*>(user)->buildListScreen(screen);
}

void AiSettingsActivity::buildListScreen(UiApp::ScreenType& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  screen.setContentMargin(
      fui::Insets{static_cast<int16_t>(metrics.topPadding + TouchHeaderBackButton::height(metrics, mappedInput)), 0,
                  static_cast<int16_t>(metrics.buttonHintsHeight), 0});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));
  std::vector<fui::ListItem> items;
  items.reserve(rows.size());
  for (size_t i = 0; i < rows.size(); ++i) {
    fui::ListItem item;
    item.label = labels[i].c_str();
    if (!subtitles[i].empty()) item.subtitle = subtitles[i].c_str();
    item.actionValue = static_cast<int16_t>(i);
    items.push_back(item);
  }
  fui::ListProps props;
  props.items = items.data();
  props.count = static_cast<uint16_t>(items.size());
  props.selectedIndex = static_cast<int16_t>(selectedIndex);
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;
  const auto shown = configureUiList(props, screen.theme(), screen.body(), UiListRowType::WithSubtitle);
  visibleRows = shown > 0 ? shown : 1;
  topIndex = scrollListBy(topIndex, 0, visibleRows, static_cast<int>(items.size()));
  props.topIndex = static_cast<uint16_t>(topIndex);
  screen.list(props);
}

void AiSettingsActivity::render(RenderLock&&) {
  renderer.clearScreen();
  const Rect header = TouchHeaderBackButton::headerRect(renderer, mappedInput);
  const char* title = mode == Mode::Full ? tr(STR_AI) : tr(STR_AI_CHANGE);
  if (mappedInput.hasTouchHardware()) {
    TouchHeaderBackButton::draw(renderer, uiTarget, header, title, false);
  } else {
    GUI.drawHeader(renderer, header, title);
  }
  uiReady = false;
  app.render();
  uiReady = true;
  const auto hints =
      mappedInput.mapLabels(mappedInput.withBackArrow(tr(STR_BACK)), tr(STR_SELECT), tr(STR_DIR_UP), tr(STR_DIR_DOWN));
  GUI.drawButtonHints(renderer, hints.btn1, hints.btn2, hints.btn3, hints.btn4);
  renderer.displayBuffer();
}

#endif  // CROSSINK_AI
