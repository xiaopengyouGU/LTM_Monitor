#ifndef AGENT_SKILLS_DIALOG_H
#define AGENT_SKILLS_DIALOG_H

#include <QDialog>

class AgentSkillsDialog final : public QDialog
{
public:
    explicit AgentSkillsDialog(QWidget *parent = nullptr);
    ~AgentSkillsDialog();

private:
    class Private;
    Private *pimpl = nullptr;
};

#endif // AGENT_SKILLS_DIALOG_H
