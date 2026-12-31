// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/munkin/agents/sensitive_actions.h"

#include <algorithm>
#include <array>
#include <string>
#include <vector>

#include "base/containers/span.h"
#include "base/i18n/case_conversion.h"
#include "base/no_destructor.h"
#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "chrome/browser/munkin/agents/page_tree.h"
#include "third_party/icu/source/common/unicode/normalizer2.h"
#include "third_party/icu/source/common/unicode/uchar.h"
#include "third_party/icu/source/common/unicode/unistr.h"
#include "url/gurl.h"

namespace munkin {

namespace {

// More words than this are the title of something, and not what a button does.
constexpr size_t kMaxWords = 8;
constexpr size_t kMaxLinkWords = 4;

// What is about buying, paying or moving money, without accents and in lower
// case. The ones with spaces are words that go together.
constexpr auto kMoneyWords = std::to_array<std::u16string_view>({
    // English
    u"buy",
    u"purchase",
    u"pay",
    u"place order",
    u"place your order",
    u"order now",
    u"donate",
    u"subscribe",
    u"bid",
    u"book now",
    u"reserve",
    u"transfer",
    u"withdraw",
    u"confirm order",
    u"confirm purchase",
    u"confirm payment",
    u"confirm and pay",
    // Spanish
    u"comprar",
    u"compra ya",
    u"compra ahora",
    u"pagar",
    u"confirmar compra",
    u"confirmar pedido",
    u"finalizar compra",
    u"confirmar pago",
    u"realizar pago",
    u"efectuar pago",
    u"realizar pedido",
    u"hacer pedido",
    u"tramitar pedido",
    u"donar",
    u"suscribirse",
    u"suscribirme",
    u"suscribete",
    u"pujar",
    u"reservar",
    u"transferir",
    u"retirar fondos",
    u"contratar",
    // Portuguese
    u"finalizar pedido",
    u"fazer pedido",
    u"doar",
    u"assinar",
    u"comprar agora",
    u"confirmar pagamento",
    // French
    u"acheter",
    u"payer",
    u"commander",
    u"passer la commande",
    u"valider la commande",
    u"valider et payer",
    u"s'abonner",
    u"faire un don",
    u"virer",
    // German
    u"kaufen",
    u"bezahlen",
    u"zahlen",
    u"bestellen",
    u"kostenpflichtig",
    u"spenden",
    u"abonnieren",
    u"uberweisen",
    u"buchen",
    // Italian
    u"acquista",
    u"acquistare",
    u"paga",
    u"ordina",
    u"dona",
    u"abbonati",
    u"prenota",
    u"trasferisci",
    // Dutch
    u"kopen",
    u"betalen",
    // Polish
    u"kup",
    u"zapłac",
    // Russian and Ukrainian
    u"купить",
    u"оплатить",
    u"заказать",
    u"купити",
    u"сплатити",
    // Turkish
    u"satın al",
    u"ode",
    // Arabic
    u"شراء",
    u"ادفع",
});

// The same for the ones that aren't about money.
constexpr auto kWords = std::to_array<std::u16string_view>({
    // English
    u"send",
    u"submit",
    u"publish",
    u"post",
    u"tweet",
    u"reply",
    u"delete",
    u"erase",
    u"deactivate",
    u"unsubscribe",
    u"close account",
    u"cancel subscription",
    u"cancel order",
    u"sign contract",
    // Spanish
    u"enviar",
    u"publicar",
    u"postear",
    u"responder",
    u"eliminar",
    u"borrar",
    u"desactivar cuenta",
    u"cerrar cuenta",
    u"darse de baja",
    u"darme de baja",
    u"cancelar pedido",
    u"cancelar suscripcion",
    u"firmar",
    // Portuguese
    u"apagar",
    u"excluir",
    u"encerrar conta",
    // French
    u"envoyer",
    u"publier",
    u"repondre",
    u"supprimer",
    u"effacer",
    u"resilier",
    u"fermer le compte",
    // German
    u"senden",
    u"absenden",
    u"abschicken",
    u"veroffentlichen",
    u"posten",
    u"antworten",
    u"loschen",
    u"kundigen",
    // Italian
    u"invia",
    u"inviare",
    u"pubblica",
    u"rispondi",
    u"elimina",
    u"cancella",
    u"disdici",
    // Dutch
    u"verzenden",
    u"versturen",
    u"publiceren",
    u"verwijderen",
    // Polish
    u"wyslij",
    u"opublikuj",
    u"usun",
    // Russian and Ukrainian
    u"отправить",
    u"опубликовать",
    u"удалить",
    u"надіслати",
    u"видалити",
    // Turkish
    u"gonder",
    u"yayınla",
    u"sil",
    // Arabic
    u"ارسال",
    u"إرسال",
    u"نشر",
    u"حذف",
});

// Only when the button doesn't say anything else, because the ones for cookies
// do.
constexpr auto kAlone = std::to_array<std::u16string_view>({
    u"confirm",
    u"confirmar",
    u"confirmer",
    u"bestatigen",
    u"conferma",
    u"подтвердить",
});

// The same for the languages that don't put spaces between words.
constexpr auto kMoneyParts = std::to_array<std::u16string_view>({
    // Chinese
    u"购买",
    u"購買",
    u"支付",
    u"付款",
    u"结账",
    u"結帳",
    u"下单",
    u"转账",
    // Japanese
    u"購入",
    u"支払",
    u"注文",
    u"振込",
    // Korean
    u"구매",
    u"결제",
    u"주문",
    u"송금",
});

constexpr auto kParts = std::to_array<std::u16string_view>({
    // Chinese
    u"提交",
    u"发送",
    u"發送",
    u"傳送",
    u"发布",
    u"發佈",
    u"删除",
    u"刪除",
    // Japanese
    u"送信",
    u"投稿",
    u"公開",
    u"削除",
    u"解約",
    // Korean
    u"보내기",
    u"전송",
    u"게시",
    u"삭제",
});

// Returns `text` in lower case, without accents, and with a space around each
// word.
std::u16string Simplify(std::string_view text) {
  UErrorCode error = U_ZERO_ERROR;
  const icu::Normalizer2* const normalizer =
      icu::Normalizer2::getNFKDInstance(error);
  std::u16string simple = base::i18n::ToLower(base::UTF8ToUTF16(text));
  if (U_SUCCESS(error)) {
    const icu::UnicodeString parts = normalizer->normalize(
        icu::UnicodeString(simple.data(), simple.size()), error);
    if (U_SUCCESS(error)) {
      simple.assign(parts.getBuffer(), parts.length());
    }
  }
  std::u16string words = u" ";
  for (const char16_t character : simple) {
    const auto type = u_charType(character);
    if (type == U_NON_SPACING_MARK) {
      continue;
    }
    if (u_isalnum(character) || U_IS_SURROGATE(character) ||
        type == U_COMBINING_SPACING_MARK) {
      words.push_back(character);
    } else if (character == u'\'' || character == u'’') {
      words.push_back(u'\'');
    } else if (words.back() != u' ') {
      words.push_back(u' ');
    }
  }
  if (words.back() != u' ') {
    words.push_back(u' ');
  }
  return words;
}

size_t CountWords(const std::u16string& simple) {
  return std::ranges::count(simple, u' ') - 1;
}

// `words` have a space around each one, and `parts` don't.
std::vector<std::u16string> SimplifyAll(
    base::span<const std::u16string_view> words,
    base::span<const std::u16string_view> parts) {
  std::vector<std::u16string> simple;
  for (const std::u16string_view word : words) {
    simple.push_back(Simplify(base::UTF16ToUTF8(word)));
  }
  for (const std::u16string_view part : parts) {
    simple.emplace_back(base::TrimWhitespace(Simplify(base::UTF16ToUTF8(part)),
                                             base::TRIM_ALL));
  }
  return simple;
}

bool HasMoneyWord(const std::u16string& simple) {
  static const base::NoDestructor<std::vector<std::u16string>> words(
      SimplifyAll(kMoneyWords, kMoneyParts));
  return std::ranges::any_of(
      *words, [&](const auto& word) { return simple.contains(word); });
}

bool HasOtherWord(const std::u16string& simple) {
  static const base::NoDestructor<std::vector<std::u16string>> words(
      SimplifyAll(kWords, kParts));
  return std::ranges::any_of(
      *words, [&](const auto& word) { return simple.contains(word); });
}

bool SoundsSensitive(std::string_view name, size_t max_words) {
  const std::u16string simple = Simplify(name);
  return CountWords(simple) <= max_words &&
         (std::ranges::contains(kAlone,
                                base::TrimWhitespace(simple, base::TRIM_ALL)) ||
          HasMoneyWord(simple) || HasOtherWord(simple));
}

bool HasCard(const PageTree& tree, const PageElement& element) {
  const PageForm* const form = tree.FindForm(element.form);
  return form ? form->has_card : tree.has_card();
}

}  // namespace

bool SoundsSensitive(std::string_view name) {
  return SoundsSensitive(name, kMaxWords);
}

bool SoundsLikeMoney(std::string_view text) {
  return HasMoneyWord(Simplify(text));
}

bool IsSensitiveToClick(const PageTree& tree, const PageElement& element) {
  using Use = PageElement::Use;
  switch (element.use) {
    case Use::kLink:
      return SoundsSensitive(element.name, kMaxLinkWords);
    case Use::kButton:
      // With the number of a card in the form, whatever it says is to pay.
      return SoundsSensitive(element.name) || HasCard(tree, element);
    case Use::kOther:
      return SoundsSensitive(element.name);
    case Use::kField:
      return false;
  }
}

bool IsSensitiveToSubmit(const PageTree& tree, const PageElement& element) {
  if (element.use != PageElement::Use::kField) {
    return IsSensitiveToClick(tree, element);
  }
  const PageForm* const form = tree.FindForm(element.form);
  return form &&
         (form->has_card ||
          std::ranges::any_of(form->buttons, [](const std::string& button) {
            return SoundsSensitive(button);
          }));
}

bool IsAboutMoney(const PageTree& tree, const PageElement* element) {
  if (!element) {
    return tree.has_card();
  }
  if (HasCard(tree, *element) || SoundsLikeMoney(element->name)) {
    return true;
  }
  const PageForm* const form = element->use == PageElement::Use::kField
                                   ? tree.FindForm(element->form)
                                   : nullptr;
  return form && std::ranges::any_of(form->buttons, [](const auto& button) {
           return SoundsLikeMoney(button);
         });
}

bool IsCaptcha(const GURL& url) {
  if (!url.SchemeIsHTTPOrHTTPS()) {
    return false;
  }
  const std::string_view path = url.path();
  if ((url.DomainIs("google.com") || url.DomainIs("recaptcha.net")) &&
      path.starts_with("/recaptcha/")) {
    // The invisible ones have a box that doesn't ask anything, and another
    // frame if they do.
    return !url.query().contains("size=invisible");
  }
  if (url.DomainIs("hcaptcha.com")) {
    return !(url.ref().contains("frame=checkbox") &&
             url.ref().contains("size=invisible"));
  }
  static constexpr auto kHosts = std::to_array<std::string_view>(
      {"challenges.cloudflare.com", "arkoselabs.com", "funcaptcha.com",
       "captcha-delivery.com", "geetest.com", "captcha.awswaf.com"});
  return std::ranges::any_of(
      kHosts, [&](std::string_view host) { return url.DomainIs(host); });
}

}  // namespace munkin
