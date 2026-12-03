#ifndef CANABLE_TIMESTAMP_H
#define CANABLE_TIMESTAMP_H

#include <QtGlobal>

class CanableTimestamp
{
public:
    void reset()
    {
        m_baseUs = 0;
        m_lastExtendedUs = 0;
        m_lastRawUs = 0;
        m_valid = false;
    }

    quint64 extend(quint32 rawUs)
    {
        if (!m_valid) {
            m_lastRawUs = rawUs;
            m_lastExtendedUs = rawUs;
            m_valid = true;
            return m_lastExtendedUs;
        }

        const quint32 halfRange = 0x80000000U;
        if (rawUs < m_lastRawUs && (m_lastRawUs - rawUs) > halfRange)
            m_baseUs += 0x100000000ULL;

        quint64 extendedUs = m_baseUs + rawUs;
        if (extendedUs < m_lastExtendedUs)
            extendedUs = m_lastExtendedUs;

        m_lastRawUs = rawUs;
        m_lastExtendedUs = extendedUs;
        return extendedUs;
    }

private:
    quint64 m_baseUs = 0;
    quint64 m_lastExtendedUs = 0;
    quint32 m_lastRawUs = 0;
    bool m_valid = false;
};

#endif // CANABLE_TIMESTAMP_H
