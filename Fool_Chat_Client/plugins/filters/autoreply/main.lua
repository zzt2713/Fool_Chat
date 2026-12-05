-- 消息过滤器示例
--
-- 宿主在每条消息投递界面前调用 on_message(fromUid, fromName, content)：
--   返回 nil     → 放行，保持原文
--   返回 字符串  → 用该字符串替换消息内容
--   返回 false   → 拦截，不投递到界面
--
-- 脚本运行在沙箱中：io / os / package / debug 均不可用，
-- 单次调用超过 2 秒会被强制中断。

-- 广告/骚扰关键词，命中直接拦截
local blocked_words = {
    "加微信",
    "刷单",
    "代开发票",
    "兼职日结",
}

-- 敏感词替换表
local replace_words = {
    ["傻逼"] = "**",
    ["滚蛋"] = "**",
}

-- 触发自动回复的问候语
local greetings = {
    ["在吗"] = "【自动回复】我现在不在，看到后会尽快回复你。",
    ["你好"] = "【自动回复】你好，稍后联系你。",
}

function on_message(from_uid, from_name, content)
    if content == nil or content == "" then
        return nil
    end

    -- 1) 广告拦截
    for _, word in ipairs(blocked_words) do
        if string.find(content, word, 1, true) then
            return false
        end
    end

    -- 2) 敏感词替换
    local replaced = content
    local changed = false
    for bad, good in pairs(replace_words) do
        local new_text, count = string.gsub(replaced, bad, good)
        if count > 0 then
            replaced = new_text
            changed = true
        end
    end
    if changed then
        return replaced
    end

    -- 3) 自动回复
    for keyword, reply in pairs(greetings) do
        if string.find(content, keyword, 1, true) then
            return reply
        end
    end

    return nil
end