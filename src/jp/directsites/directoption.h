// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef DIRECTOPTION_H
#define DIRECTOPTION_H

class FeedPropertiesDialog;

namespace DirectOption {
// フィードのプロパティの「認証」に、直接つなぐ設定を足す。プロキシを使わない環境では出さない
void addPropertiesOption(FeedPropertiesDialog *dialog, int feedId);
}

#endif // DIRECTOPTION_H
