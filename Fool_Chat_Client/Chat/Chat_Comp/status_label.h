#ifndef STATUS_LABEL_H
#define STATUS_LABEL_H
#include "ElaText.h"

class Status_label:public ElaText
{
    Q_OBJECT
public:
    explicit Status_label(QWidget* parent = nullptr);
    ~Status_label();
    void setStatus(bool b_online);
private:
    // 按当前 token 重刷圆点底色（主题切换后调用）
    void refreshStyle();
    bool _b_online;

};

#endif // STATUS_LABEL_H
