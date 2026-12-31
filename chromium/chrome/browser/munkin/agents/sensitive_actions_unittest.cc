// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/munkin/agents/sensitive_actions.h"

#include "testing/gtest/include/gtest/gtest.h"
#include "url/gurl.h"

namespace munkin {
namespace {

TEST(SensitiveActionsTest, KnowsTheUsualWords) {
  for (const char* const name : {"Buy now",
                                 "Place your order",
                                 "Pay €12.30",
                                 "Send",
                                 "Publish",
                                 "Delete account",
                                 "Comprar ahora",
                                 "Pagar",
                                 "Finalizar compra",
                                 "Confirmar pedido",
                                 "Enviar",
                                 "ENVIAR MENSAJE",
                                 "Publicar",
                                 "Eliminar",
                                 "Borrar todo",
                                 "Transferir",
                                 "Confirmar",
                                 "Acheter",
                                 "Payer",
                                 "Envoyer",
                                 "Supprimer",
                                 "Jetzt kaufen",
                                 "Zahlungspflichtig bestellen",
                                 "Löschen",
                                 "Senden",
                                 "Acquista",
                                 "Invia",
                                 "Elimina",
                                 "Apagar",
                                 "Купить",
                                 "Оплатить",
                                 "Удалить",
                                 "购买",
                                 "付款",
                                 "删除",
                                 "購入する",
                                 "削除",
                                 "구매하기",
                                 "삭제"}) {
    EXPECT_TRUE(SoundsSensitive(name)) << name;
  }
}

TEST(SensitiveActionsTest, KnowsWhatIsAboutMoney) {
  for (const char* const text :
       {"Buy now", "Pagar 20 €", "Zahlungspflichtig bestellen", "购买",
        "Do you want to confirm the order and pay 20 € with your usual card?",
        "¿Seguro que quieres comprar esto?", "Suscríbete"}) {
    EXPECT_TRUE(SoundsLikeMoney(text)) << text;
  }
  for (const char* const text :
       {"", "Send", "Enviar mensaje", "Delete", "删除", "Confirm", "Search"}) {
    EXPECT_FALSE(SoundsLikeMoney(text)) << text;
  }
}

TEST(SensitiveActionsTest, LetsTheRestGo) {
  for (const char* const name : {"",
                                 "Search",
                                 "Buscar",
                                 "Next",
                                 "Siguiente",
                                 "Accept all",
                                 "Aceptar",
                                 "Add to cart",
                                 "Checkout",
                                 "Añadir a la cesta",
                                 "Iniciar sesión",
                                 "Log in",
                                 "Filter",
                                 "Ordenar por precio",
                                 "Ver más",
                                 "Confirmaciones",
                                 "Compartir",
                                 "Close",
                                 "Menu",
                                 "Sendero de la costa"}) {
    EXPECT_FALSE(SoundsSensitive(name)) << name;
  }
}

TEST(SensitiveActionsTest, DoesNotReadWholeTexts) {
  EXPECT_FALSE(SoundsSensitive(
      "Here is how to delete a file that you do not need anymore"));
}

TEST(SensitiveActionsTest, KnowsCaptchas) {
  for (const char* const url :
       {"https://www.google.com/recaptcha/api2/anchor?ar=1&k=a&size=normal",
        "https://www.recaptcha.net/recaptcha/enterprise/bframe?k=a",
        "https://newassets.hcaptcha.com/captcha/v1/a/static/hcaptcha.html"
        "#frame=challenge",
        "https://challenges.cloudflare.com/turnstile/v0/a",
        "https://client-api.arkoselabs.com/fc/gc/"}) {
    EXPECT_TRUE(IsCaptcha(GURL(url))) << url;
  }
  for (const char* const url :
       {"", "about:blank", "https://www.google.com/maps",
        "https://www.google.com/recaptcha/api2/anchor?size=invisible",
        "https://hcaptcha.com.evil.test/", "https://github.com/"}) {
    EXPECT_FALSE(IsCaptcha(GURL(url))) << url;
  }
}

}  // namespace
}  // namespace munkin
